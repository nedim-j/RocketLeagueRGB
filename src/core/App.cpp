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
      m_layout(buildLayout(referenceKeyboard())),
      m_live([this](const Paint* p) { return liveSink(p); }, m_settings.maxWritesPerSecond),
      m_previewPlayer([this](const Paint* p) { return previewSink(p); },
                      m_settings.maxWritesPerSecond)
{
    m_clock.start();
    m_engine = std::make_unique<Engine>(m_layout, m_settings.engineConfig());
    connect(&m_client, &StatsClient::message, this, &App::feed);
    connect(&m_client, &StatsClient::lost, this, &App::onLost);
    connect(&m_client, &StatsClient::receivingChanged, this, [this](bool on) {
        qInfo("[RocketLeagueRGB] %s", on ? "receiving from Rocket League" : "Rocket League gone");
        emit statusChanged();
    });
    connect(&m_live, &Player::effectStarted, this, [this](const QString& name) {
        qInfo("[RocketLeagueRGB] effect: %s", qPrintable(name));
        emit effectStarted(name);
    });
    m_previewTimer.setSingleShot(true);
    m_previewTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_previewTimer, &QTimer::timeout, this, &App::runPreview);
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
    m_live.shutdown();
    if (m_device)
        m_device->restore();
    setDisplay(std::nullopt);
}

void App::save()
{
    QString error;
    if (!m_settings.save(m_settingsPath, &error))
        m_settingsError = error;
}

// --- keyboard ---------------------------------------------------------------

void App::setDevice(Device* device, const DeviceInfo& info)
{
    endPreview(false);
    m_device = device;
    m_layout = buildLayout(device ? info : referenceKeyboard());
    qInfo("[RocketLeagueRGB] keyboard: %s (%d lights, %d known keys)",
          device ? qPrintable(info.name) : "none", m_layout.ledCount, int(m_layout.keys.size()));
    apply(m_engine->reconfigure(m_layout, m_settings.engineConfig()));
    m_live.resync();
    emit statusChanged();
    emit settingsChanged();  // the keys for the boost bar may differ
}

void App::redraw()
{
    if (m_settings.effectsOn && m_previewEffect.isEmpty())
        m_live.resync();
}

void App::setEffectsOn(bool on)
{
    if (m_settings.effectsOn == on)
        return;
    m_settings.effectsOn = on;
    save();
    if (m_previewEffect.isEmpty()) {
        if (on) {
            m_live.resync();
        } else {
            setDisplay(std::nullopt);
            if (m_device)
                m_device->restore();
        }
    }
    emit statusChanged();
}

// Decides what reaches the keyboard. While effects are off or a preview runs,
// the live picture is kept back and written again afterwards.
bool App::liveSink(const Paint* paint)
{
    m_liveShown = paint ? std::optional<Paint>(*paint) : std::nullopt;
    if (!m_settings.effectsOn)
        return true;
    const bool previewing = !m_previewEffect.isEmpty();
    if (!previewing)
        setDisplay(m_liveShown);
    if (!m_device || (previewing && m_settings.previewOnKeyboard))
        return true;
    const bool ok = paint ? m_device->show(*paint) : m_device->restore();
    if (!ok)
        qWarning("[RocketLeagueRGB] keyboard write failed, trying again later");
    return ok;
}

bool App::previewSink(const Paint* paint)
{
    if (m_previewEffect.isEmpty() || !paint)
        return true;  // the end of a preview is handled in endPreview()
    setDisplay(*paint);
    if (m_device && m_settings.previewOnKeyboard)
        return m_device->show(*paint);
    return true;
}

void App::setDisplay(const std::optional<Paint>& paint)
{
    if (paint == m_display)
        return;
    m_display = paint;
    emit displayChanged();
}

// --- settings ---------------------------------------------------------------

void App::changeSettings(const std::function<void(Settings&)>& change)
{
    const Settings before = m_settings;
    change(m_settings);
    save();
    m_live.setMaxWritesPerSecond(m_settings.maxWritesPerSecond);
    m_previewPlayer.setMaxWritesPerSecond(m_settings.maxWritesPerSecond);
    reconfigure();
    if (before.host != m_settings.host || before.webPort != m_settings.webPort ||
        before.tcpPort != m_settings.tcpPort)
        start();
    if (before.previewOnKeyboard && !m_settings.previewOnKeyboard && !m_previewEffect.isEmpty())
        stopPreview();
    emit settingsChanged();
}

void App::reconfigure()
{
    apply(m_engine->reconfigure(m_layout, m_settings.engineConfig()));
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
    apply(m_engine->handle(event, data, now()));
    if (found != playerFound()) {
        qInfo("[RocketLeagueRGB] %s", playerFound() ? qPrintable(QString("found you, team %1").arg(team()))
                                                    : "you are not in this match");
        emit statusChanged();
    }
}

void App::onLost()
{
    apply(m_engine->disconnected());
    if (!m_players.isEmpty()) {
        m_players.clear();
        emit playersChanged();
    }
    emit statusChanged();
}

void App::apply(const std::vector<Action>& actions)
{
    for (const Action& action : actions)
        m_live.apply(action);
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
}

// --- setup and undo ---------------------------------------------------------

QString App::gameFile() const
{
    if (!m_settings.gameFile.isEmpty() && QFile::exists(m_settings.gameFile))
        return m_settings.gameFile;
    return game::findSettings(QDir::homePath());
}

game::Result App::setUp()
{
    const QString path = gameFile();
    if (path.isEmpty())
        return {false, "Rocket League was not found. This works for Steam games for now."};
    if (game::running())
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
    if (!path.isEmpty() && QFile::exists(path + ".bak") && game::running())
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
    m_live.setMaxWritesPerSecond(m_settings.maxWritesPerSecond);
    m_previewPlayer.setMaxWritesPerSecond(m_settings.maxWritesPerSecond);
    reconfigure();
    m_live.resync();
    result.message += " All settings are back to their defaults.";
    emit settingsChanged();
    emit statusChanged();
    return result;
}

// --- previews ---------------------------------------------------------------

void App::preview(const QString& effect)
{
    endPreview(false);
    EngineConfig config = m_settings.engineConfig();
    config.primaryId = PREVIEW_PLAYER_ID;
    config.name.clear();
    config.enabled[effect] = true;
    m_previewEngine = std::make_unique<Engine>(m_layout, config);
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
        for (const Action& action : m_previewEngine->handle(e.event, e.data, e.at))
            m_previewPlayer.apply(action);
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
    m_previewEffect.clear();  // first, so the preview player's last write is ignored
    m_previewPlayer.shutdown();
    m_previewEngine.reset();
    if (handBack) {
        if (m_settings.effectsOn) {
            setDisplay(m_liveShown);
            m_live.resync();
        } else {
            setDisplay(std::nullopt);
            if (m_device)
                m_device->restore();
        }
    }
    emit previewChanged();
}

}  // namespace rl
