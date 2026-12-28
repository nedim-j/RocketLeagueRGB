#include "Settings.h"

#include "Effects.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>

namespace rl {

namespace {

// The effect settings in a JSON object, as "colors", "effects",
// "team_colors" and "timing". Unknown names and bad values are left out.
void readEffects(const QJsonObject& o, QHash<QString, Rgb>& colors, QHash<QString, bool>& enabled,
                 QHash<QString, bool>& teamColored, QHash<QString, double>& timing)
{
    const QJsonObject colorsJson = o.value("colors").toObject();
    for (auto it = colorsJson.begin(); it != colorsJson.end(); ++it) {
        Rgb color;
        const auto& known = defaultColors();
        const bool isKnown = std::any_of(known.begin(), known.end(),
                                         [&](const auto& c) { return c.first == it.key(); });
        if (isKnown && parseHex(it.value().toString(), &color))
            colors[it.key()] = color;
    }
    const QJsonObject enabledJson = o.value("effects").toObject();
    for (const EffectInfo& effect : effectList())
        if (enabledJson.value(effect.key).isBool())
            enabled[effect.key] = enabledJson.value(effect.key).toBool();
    const QJsonObject teamJson = o.value("team_colors").toObject();
    for (const QString& key : teamColorEffects())
        if (teamJson.value(key).isBool())
            teamColored[key] = teamJson.value(key).toBool();
    const QJsonObject timingJson = o.value("timing").toObject();
    for (const Timing& t : timingList())
        if (timingJson.value(t.key).isDouble())
            timing[t.key] = std::clamp(timingJson.value(t.key).toDouble(), t.min, t.max);
}

void writeEffects(QJsonObject& o, const QHash<QString, Rgb>& colors,
                  const QHash<QString, bool>& enabled, const QHash<QString, bool>& teamColored,
                  const QHash<QString, double>& timing)
{
    QJsonObject colorsJson, enabledJson, teamJson, timingJson;
    for (auto it = colors.begin(); it != colors.end(); ++it)
        colorsJson[it.key()] = toHex(it.value());
    for (auto it = enabled.begin(); it != enabled.end(); ++it)
        enabledJson[it.key()] = it.value();
    for (auto it = teamColored.begin(); it != teamColored.end(); ++it)
        teamJson[it.key()] = it.value();
    for (auto it = timing.begin(); it != timing.end(); ++it)
        timingJson[it.key()] = it.value();
    o["colors"] = colorsJson;
    o["effects"] = enabledJson;
    o["team_colors"] = teamJson;
    o["timing"] = timingJson;
}

template <class T>
void overlay(QHash<QString, T>& base, const QHash<QString, T>& own)
{
    for (auto it = own.begin(); it != own.end(); ++it)
        base[it.key()] = it.value();
}

}  // namespace

Settings Settings::defaults()
{
    Settings s;
    for (const auto& [key, color] : defaultColors())
        s.colors[key] = color;
    for (const EffectInfo& effect : effectList())
        s.enabled[effect.key] = true;
    for (const QString& key : teamColorEffects())
        s.teamColored[key] = true;
    for (const Timing& t : timingList())
        s.timing[t.key] = t.value;
    return s;
}

Settings Settings::load(const QString& path, QString* error)
{
    Settings s = defaults();
    QFile file(path);
    if (!file.exists())
        return s;
    QJsonParseError parseError{};
    const QJsonDocument doc =
        file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll(), &parseError)
                                       : QJsonDocument();
    if (!doc.isObject()) {
        if (error)
            *error = QString("%1: %2").arg(path, parseError.errorString());
        return s;
    }
    const QJsonObject o = doc.object();
    s.effectsOn = o.value("effects_on").toBool(s.effectsOn);
    const QJsonObject player = o.value("player").toObject();
    s.primaryId = player.value("primary_id").toString();
    s.playerName = player.value("name").toString();
    auto readDevice = [](const QJsonObject& d) {
        DeviceSettings ds;
        ds.on = d.value("on").toBool(true);
        ds.boostKeys = d.value("boost_keys").toString();
        const QString score = d.value("score_keys").toString();
        if (score == "split" || score == "digits" || score == "numpad")
            ds.scoreKeys = score;
        readEffects(d, ds.colors, ds.enabled, ds.teamColored, ds.timing);
        ds.repeatSeconds = std::clamp(d.value("repeat_seconds").toDouble(-1), -1.0, 60.0);
        return ds;
    };
    const QJsonObject devices = o.value("devices").toObject();
    for (auto it = devices.begin(); it != devices.end(); ++it)
        s.devices[it.key()] = readDevice(it.value().toObject());
    // Before several devices: one "keyboard" with the output settings in it.
    const QJsonObject keyboard = o.value("keyboard").toObject();
    const QString oldName = keyboard.value("name").toString();
    if (!oldName.isEmpty() && devices.isEmpty())
        s.devices[oldName + " @ " + keyboard.value("location").toString()] = readDevice(keyboard);
    const QJsonObject output = o.contains("output") ? o.value("output").toObject() : keyboard;
    s.maxWritesPerSecond =
        std::clamp(output.value("max_writes_per_second").toDouble(s.maxWritesPerSecond), 1.0, 60.0);
    s.previewOnDevices = output.value("preview_on_devices")
                             .toBool(output.value("preview_on_keyboard").toBool(s.previewOnDevices));
    s.afterGame = output.value("after_game").toString();
    const QJsonObject game = o.value("game").toObject();
    s.host = game.value("host").toString(s.host);
    s.webPort = game.value("web_port").toInt(s.webPort);
    s.tcpPort = game.value("tcp_port").toInt(s.tcpPort);
    s.packetRate = std::clamp(game.value("packet_rate").toInt(s.packetRate), 1, 120);
    s.gameFile = game.value("file").toString();
    readEffects(o, s.colors, s.enabled, s.teamColored, s.timing);
    return s;
}

bool Settings::save(const QString& path, QString* error) const
{
    QJsonObject devicesJson;
    for (auto it = devices.begin(); it != devices.end(); ++it) {
        QJsonObject d{{"on", it->on},
                      {"boost_keys", it->boostKeys},
                      {"score_keys", it->scoreKeys},
                      {"repeat_seconds", it->repeatSeconds}};
        writeEffects(d, it->colors, it->enabled, it->teamColored, it->timing);
        devicesJson[it.key()] = d;
    }
    QJsonObject o{
        {"effects_on", effectsOn},
        {"player", QJsonObject{{"primary_id", primaryId}, {"name", playerName}}},
        {"devices", devicesJson},
        {"output", QJsonObject{{"max_writes_per_second", maxWritesPerSecond},
                               {"preview_on_devices", previewOnDevices},
                               {"after_game", afterGame}}},
        {"game", QJsonObject{{"host", host},
                             {"web_port", webPort},
                             {"tcp_port", tcpPort},
                             {"packet_rate", packetRate},
                             {"file", gameFile}}},
    };
    writeEffects(o, colors, enabled, teamColored, timing);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(QJsonDocument(o).toJson()) < 0 || !file.commit()) {
        if (error)
            *error = QString("Can't save the settings to %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

EngineConfig Settings::engineConfig(const DeviceSettings& device) const
{
    EngineConfig c;
    c.primaryId = primaryId;
    c.name = playerName;
    c.colors = colors;
    overlay(c.colors, device.colors);
    c.enabled = enabled;
    overlay(c.enabled, device.enabled);
    c.boostKeys = device.boostKeys.isEmpty() ? QString("function") : device.boostKeys;
    c.scoreKeys = device.scoreKeys;
    c.timing = timing;
    overlay(c.timing, device.timing);
    c.teamColored = teamColored;
    overlay(c.teamColored, device.teamColored);
    return c;
}

}  // namespace rl
