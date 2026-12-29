#include "App.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>

namespace rl {

App::App(const QString& settingsPath, QObject* parent)
    : QObject(parent),
      m_settingsPath(settingsPath),
      m_settings(Settings::load(settingsPath, &m_settingsError)),
      m_state(buildLayout(referenceKeyboard()), m_settings.engineConfig())
{
    m_clock.start();
    connect(&m_client, &StatsClient::message, this, &App::feed);
    connect(&m_client, &StatsClient::lost, this, &App::onLost);
    connect(&m_client, &StatsClient::receivingChanged, this, [this](bool on) {
        qInfo("[RocketLeagueRGB] %s", on ? "receiving from Rocket League" : "Rocket League gone");
        emit statusChanged();
    });
    m_previewTimer.setSingleShot(true);
    m_previewTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_previewTimer, &QTimer::timeout, this, &App::runPreview);
    updateOutputs();
}

App::~App()
{
    shutdown();
}

void App::start()
{
    m_client.start(m_settings.host, m_settings.webPort, m_settings.tcpPort);
}

void App::shutdown()
{
    m_client.stop();
    endPreview(false);
    for (auto& out : m_outputs) {
        out->live->shutdown();
        if (out->device)
            out->device->restore();
        setDisplay(*out, std::nullopt);
    }
}

void App::save()
{
    QString error;
    if (!m_settings.save(m_settingsPath, &error))
        m_settingsError = error;
}

// --- devices ----------------------------------------------------------------

void App::setDevices(const std::vector<AvailableDevice>& devices)
{
    m_devices = devices;
    updateOutputs();
    emit devicesChanged();
    emit statusChanged();
}

// Keyboards and game controllers are used by default; other devices (a
// mainboard, a mouse) only when switched on. A model listed twice by OpenRGB
// is used once.
DeviceSettings App::defaultsFor(const AvailableDevice& device) const
{
    DeviceSettings s;
    bool listedBefore = false;
    for (const AvailableDevice& other : m_devices) {
        if (&other == &device || other.id() == device.id())
            break;
        listedBefore = listedBefore || other.info.name == device.info.name;
    }
    s.on = device.info.kind != DeviceKind::Other && !listedBefore;
    s.boostKeys = defaultBoostKeys(buildLayout(device.info));
    // Steam can set a game controller's light; paint it again now and then.
    s.repeatSeconds = device.info.kind == DeviceKind::Gamepad ? GAMEPAD_REPEAT_SECONDS : 0;
    return s;
}

EngineConfig App::effectSettings(const QString& id) const
{
    return id.isEmpty() ? m_settings.engineConfig() : m_settings.engineConfig(deviceSettings(id));
}

DeviceSettings App::deviceSettings(const QString& id) const
{
    for (const AvailableDevice& d : m_devices) {
        if (d.id() != id)
            continue;
        const DeviceSettings defaults = defaultsFor(d);
        if (!m_settings.devices.contains(id))
            return defaults;
        DeviceSettings s = m_settings.devices.value(id);
        if (s.boostKeys.isEmpty())
            s.boostKeys = defaults.boostKeys;
        if (s.repeatSeconds < 0)
            s.repeatSeconds = defaults.repeatSeconds;
        return s;
    }
    return m_settings.devices.value(id);
}

void App::changeDevice(const QString& id, const std::function<void(DeviceSettings&)>& change)
{
    DeviceSettings s = deviceSettings(id);
    change(s);
    changeSettings([&](Settings& settings) { settings.devices[id] = s; });
}

QStringList App::inUse() const
{
    QStringList ids;
    for (const auto& out : m_outputs)
        if (out->device)
            ids << out->id;
    return ids;
}

const App::Output* App::output(const QString& id) const
{
    for (const auto& out : m_outputs)
        if (out->id == id)
            return out.get();
    return m_outputs.front().get();
}

const Layout& App::layout(const QString& id) const
{
    return output(id)->layout;
}

const std::optional<Paint>& App::displayed(const QString& id) const
{
    return output(id)->display;
}

// Matches the outputs to the devices that are on. Outputs that stay keep
// their state; new ones start from the match as it is.
void App::updateOutputs()
{
    struct Wanted {
        QString id;
        Device* device;
        DeviceInfo info;
        DeviceSettings settings;
    };
    std::vector<Wanted> wanted;
    for (const AvailableDevice& d : m_devices) {
        const DeviceSettings s = deviceSettings(d.id());
        if (s.on && d.device)
            wanted.push_back({d.id(), d.device, d.info, s});
    }
    if (wanted.empty()) {
        DeviceSettings standIn;
        standIn.boostKeys = "function";
        wanted.push_back({QString(), nullptr, referenceKeyboard(), standIn});
    }

    std::vector<std::unique_ptr<Output>> next;
    for (const Wanted& w : wanted) {
        auto same = std::find_if(m_outputs.begin(), m_outputs.end(), [&](const auto& out) {
            return out && out->id == w.id && out->device == w.device;
        });
        if (same == m_outputs.end()) {
            next.push_back(makeOutput(w.id, w.device, w.info, w.settings));
            continue;
        }
        std::unique_ptr<Output> out = std::move(*same);
        out->info = w.info;
        out->layout = buildLayout(w.info);
        out->settings = w.settings;
        out->live->setRepeatSeconds(w.settings.repeatSeconds);
        apply(*out, out->engine->reconfigure(out->layout, m_settings.engineConfig(w.settings)));
        next.push_back(std::move(out));
    }
    for (auto& old : m_outputs)
        if (old)
            dropOutput(*old);
    m_outputs = std::move(next);
    emit displayChanged();
}

std::unique_ptr<App::Output> App::makeOutput(const QString& id, Device* device,
                                             const DeviceInfo& info,
                                             const DeviceSettings& settings)
{
    auto out = std::make_unique<Output>();
    out->id = id;
    out->device = device;
    out->info = info;
    out->layout = buildLayout(info);
    out->settings = settings;
    out->engine = std::make_unique<Engine>(m_state);  // what is known about the match
    Output* raw = out.get();
    out->live = std::make_unique<Player>([this, raw](const Paint* p) { return liveSink(*raw, p); },
                                         m_settings.maxWritesPerSecond);
    out->previewPlayer = std::make_unique<Player>(
        [this, raw](const Paint* p) { return previewSink(*raw, p); },
        m_settings.maxWritesPerSecond);
    out->live->setRepeatSeconds(settings.repeatSeconds);
    connect(out->live.get(), &Player::effectStarted, this, [this, raw](const QString& name) {
        if (!m_outputs.empty() && m_outputs.front().get() == raw) {  // once, not per device
            qInfo("[RocketLeagueRGB] effect: %s", qPrintable(name));
            emit effectStarted(name);
        }
    });
    if (device)
        qInfo("[RocketLeagueRGB] drawing on %s (%d lights, %d known keys)", qPrintable(info.name),
              out->layout.ledCount, int(out->layout.keys.size()));
    out->engine->reconfigure(out->layout, m_settings.engineConfig(settings));
    // A new player knows nothing yet: give it the picture of the match so far.
    if (out->engine->base())
        out->live->apply(Action::setBase(*out->engine->base()));
    return out;
}

void App::dropOutput(Output& out)
{
    if (out.device)
        qInfo("[RocketLeagueRGB] no longer drawing on %s", qPrintable(out.info.name));
    out.previewPlayer->shutdown();
    out.live->shutdown();
    if (out.device)
        out.device->restore();
}

void App::redraw()
{
    if (m_settings.effectsOn && m_previewEffect.isEmpty())
        for (auto& out : m_outputs)
            out->live->resync();
}

void App::setEffectsOn(bool on)
{
    if (m_settings.effectsOn == on)
        return;
    m_settings.effectsOn = on;
    save();
    if (m_previewEffect.isEmpty()) {
        for (auto& out : m_outputs) {
            if (on) {
                out->live->resync();
            } else {
                setDisplay(*out, std::nullopt);
                if (out->device)
                    out->device->restore();
            }
        }
    }
    emit statusChanged();
}

// Decides what reaches a device. While effects are off or a preview runs,
// the live picture is kept back and written again afterwards.
bool App::liveSink(Output& out, const Paint* paint)
{
    out.liveShown = paint ? std::optional<Paint>(*paint) : std::nullopt;
    if (!m_settings.effectsOn)
        return true;
    const bool previewing = !m_previewEffect.isEmpty();
    if (!previewing)
        setDisplay(out, out.liveShown);
    if (!out.device || (previewing && m_settings.previewOnDevices))
        return true;
    const bool ok = paint ? out.device->show(*paint) : out.device->restore();
    if (!ok)
        qWarning("[RocketLeagueRGB] write to %s failed, trying again later",
                 qPrintable(out.info.name));
    return ok;
}

bool App::previewSink(Output& out, const Paint* paint)
{
    if (m_previewEffect.isEmpty() || !paint)
        return true;  // the end of a preview is handled in endPreview()
    setDisplay(out, *paint);
    if (out.device && m_settings.previewOnDevices)
        return out.device->show(*paint);
    return true;
}

void App::setDisplay(Output& out, const std::optional<Paint>& paint)
{
    if (paint == out.display)
        return;
    out.display = paint;
    emit displayChanged();
}

// --- settings ---------------------------------------------------------------

void App::changeSettings(const std::function<void(Settings&)>& change)
{
    const Settings before = m_settings;
    change(m_settings);
    save();
    for (auto& out : m_outputs) {
        out->live->setMaxWritesPerSecond(m_settings.maxWritesPerSecond);
        out->previewPlayer->setMaxWritesPerSecond(m_settings.maxWritesPerSecond);
    }
    reconfigure();
    if (before.host != m_settings.host || before.webPort != m_settings.webPort ||
        before.tcpPort != m_settings.tcpPort)
        start();
    if (before.previewOnDevices && !m_settings.previewOnDevices && !m_previewEffect.isEmpty())
        stopPreview();
    emit settingsChanged();
}

void App::reconfigure()
{
    m_state.reconfigure(m_state.layout(), m_settings.engineConfig());
    updateOutputs();
}

void App::choosePlayer(const SeenPlayer& player)
{
    changeSettings([&](Settings& s) {
        s.primaryId = player.primaryId;
        s.playerName = player.name;
    });
    emit statusChanged();
}

// --- the game ---------------------------------------------------------------

void App::feed(const QString& event, const QJsonObject& data)
{
    const bool found = playerFound();
    if (event == "UpdateState")
        rememberPlayers(data);
    else if (event == "MatchDestroyed" && !m_players.isEmpty()) {
        m_players.clear();
        emit playersChanged();
    }
    const double t = now();
    m_state.handle(event, data, t);
    for (auto& out : m_outputs)
        apply(*out, out->engine->handle(event, data, t));
    if (found != playerFound()) {
        qInfo("[RocketLeagueRGB] %s", playerFound() ? qPrintable(QString("found you, team %1").arg(team()))
                                                    : "you are not in this match");
        emit statusChanged();
    }
}

void App::onLost()
{
    m_state.disconnected();
    for (auto& out : m_outputs)
        apply(*out, out->engine->disconnected());
    if (!m_players.isEmpty()) {
        m_players.clear();
        emit playersChanged();
    }
    emit statusChanged();
}

void App::apply(Output& out, const std::vector<Action>& actions)
{
    for (const Action& action : actions)
        out.live->apply(action);
}

void App::rememberPlayers(const QJsonObject& data)
{
    QList<SeenPlayer> players;
    for (const QJsonValue& value : data.value("Players").toArray()) {
        const QJsonObject p = value.toObject();
        const QString id = p.value("PrimaryId").toString();
        if (id.isEmpty() || id.section('|', 0, 0) == "Unknown")  // bots
            continue;
        const int team = p.value("TeamNum").isDouble() ? p.value("TeamNum").toInt() : -1;
        players.append({p.value("Name").toString(), id, team});
    }
    if (players != m_players) {
        m_players = players;
        emit playersChanged();
    }
    if (m_settings.primaryId.isEmpty())
        chooseCameraPlayer(data);
}

// In your own match the game's camera follows you: with no player chosen yet,
// take that one. Not during replays or after the match (the camera moves to
// others then), and never a bot. "This is me" still changes it.
void App::chooseCameraPlayer(const QJsonObject& data)
{
    const QJsonObject game = data.value("Game").toObject();
    if (!game.value("bHasTarget").toBool() || game.value("bReplay").toBool() ||
        game.value("bHasWinner").toBool())
        return;
    // Values that are zero are left out, so a missing Shortcut is 0.
    const int shortcut = game.value("Target").toObject().value("Shortcut").toInt(0);
    for (const QJsonValue& value : data.value("Players").toArray()) {
        const QJsonObject p = value.toObject();
        const QString id = p.value("PrimaryId").toString();
        if (p.value("Shortcut").toInt(0) != shortcut || id.isEmpty() ||
            id.section('|', 0, 0) == "Unknown")
            continue;
        qInfo("[RocketLeagueRGB] chose you as the player the game's camera follows");
        choosePlayer({p.value("Name").toString(), id,
                      p.value("TeamNum").isDouble() ? p.value("TeamNum").toInt() : -1});
        return;
    }
}

// --- setup and undo ---------------------------------------------------------

QString App::gameFile() const
{
    if (!m_settings.gameFile.isEmpty() && QFile::exists(m_settings.gameFile))
        return m_settings.gameFile;
    return m_findGame();
}

bool App::statsApiOff() const
{
    const QString path = gameFile();
    return !path.isEmpty() && QFile::exists(path) && !game::isOn(path);
}

void App::setGameChecks(std::function<QString()> find, std::function<bool()> running)
{
    m_findGame = std::move(find);
    m_gameRunning = std::move(running);
}

game::Result App::setUp()
{
    const QString path = gameFile();
    if (path.isEmpty())
        return {false, "Rocket League was not found. This works for Steam games for now."};
    if (m_gameRunning())
        return {false, "Close Rocket League first, then press Set up again. The game would "
                       "overwrite the change."};
    game::Result result = game::enable(path, m_settings.packetRate);
    if (result.ok && m_settings.gameFile != path)
        changeSettings([&](Settings& s) { s.gameFile = path; });
    return result;
}

game::Result App::undo()
{
    const QString path = gameFile();
    if (!path.isEmpty() && QFile::exists(path + ".bak") && m_gameRunning())
        return {false, "Close Rocket League first, then press Undo again."};
    game::Result result =
        path.isEmpty() ? game::Result{true, "Rocket League was not found, so the game's file "
                                            "was left alone."}
                       : game::restore(path);
    if (!result.ok)
        return result;
    endPreview(false);
    m_settings = Settings::defaults();
    QFile::remove(m_settingsPath);
    for (auto& out : m_outputs) {
        out->live->setMaxWritesPerSecond(m_settings.maxWritesPerSecond);
        out->previewPlayer->setMaxWritesPerSecond(m_settings.maxWritesPerSecond);
    }
    reconfigure();
    for (auto& out : m_outputs)
        out->live->resync();
    result.message += " All settings are back to their defaults.";
    emit settingsChanged();
    emit devicesChanged();
    emit statusChanged();
    return result;
}

// --- previews ---------------------------------------------------------------

void App::preview(const QString& effect)
{
    endPreview(false);
    for (auto& out : m_outputs) {
        EngineConfig config = m_settings.engineConfig(out->settings);
        config.primaryId = PREVIEW_PLAYER_ID;
        config.name.clear();
        config.enabled[effect] = true;
        out->previewEngine = std::make_unique<Engine>(out->layout, config);
    }
    m_previewScript = previewFor(effect);
    m_previewNext = 0;
    m_previewEffect = effect;
    m_previewClock.start();
    emit previewChanged();
    runPreview();
}

void App::stopPreview()
{
    endPreview(true);
}

void App::runPreview()
{
    if (m_previewEffect.isEmpty())
        return;
    const double t = m_previewClock.nsecsElapsed() / 1e9;
    while (m_previewNext < m_previewScript.events.size() &&
           m_previewScript.events[m_previewNext].at <= t + 0.001) {
        const ScriptEvent& e = m_previewScript.events[m_previewNext++];
        for (auto& out : m_outputs)
            if (out->previewEngine)  // a device switched on during the preview has none
                for (const Action& action : out->previewEngine->handle(e.event, e.data, e.at))
                    out->previewPlayer->apply(action);
    }
    const double next = m_previewNext < m_previewScript.events.size()
                            ? m_previewScript.events[m_previewNext].at
                            : m_previewScript.length;
    if (m_previewNext >= m_previewScript.events.size() && t >= m_previewScript.length) {
        endPreview(true);
        return;
    }
    m_previewTimer.start(std::max(0, int((next - t) * 1000)));
}

void App::endPreview(bool handBack)
{
    m_previewTimer.stop();
    if (m_previewEffect.isEmpty())
        return;
    m_previewEffect.clear();  // first, so the preview players' last writes are ignored
    for (auto& out : m_outputs) {
        out->previewPlayer->shutdown();
        out->previewEngine.reset();
        if (!handBack)
            continue;
        if (m_settings.effectsOn) {
            setDisplay(*out, out->liveShown);
            out->live->resync();
        } else {
            setDisplay(*out, std::nullopt);
            if (out->device)
                out->device->restore();
        }
    }
    emit previewChanged();
}

}  // namespace rl
