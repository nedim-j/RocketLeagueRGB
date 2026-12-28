#include "Settings.h"

#include "Effects.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

namespace rl {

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
    const QJsonObject device = o.value("keyboard").toObject();
    s.deviceName = device.value("name").toString();
    s.deviceLocation = device.value("location").toString();
    s.boostKeys = device.value("boost_keys").toString(s.boostKeys);
    const QString score = device.value("score_keys").toString();
    if (score == "split" || score == "digits" || score == "numpad")
        s.scoreKeys = score;
    s.maxWritesPerSecond =
        std::clamp(device.value("max_writes_per_second").toDouble(s.maxWritesPerSecond), 1.0, 60.0);
    s.previewOnKeyboard = device.value("preview_on_keyboard").toBool(s.previewOnKeyboard);
    s.afterGame = device.value("after_game").toString();
    const QJsonObject game = o.value("game").toObject();
    s.host = game.value("host").toString(s.host);
    s.webPort = game.value("web_port").toInt(s.webPort);
    s.tcpPort = game.value("tcp_port").toInt(s.tcpPort);
    s.packetRate = std::clamp(game.value("packet_rate").toInt(s.packetRate), 1, 120);
    s.gameFile = game.value("file").toString();
    const QJsonObject colors = o.value("colors").toObject();
    for (auto it = colors.begin(); it != colors.end(); ++it) {
        Rgb color;
        if (s.colors.contains(it.key()) && parseHex(it.value().toString(), &color))
            s.colors[it.key()] = color;
    }
    const QJsonObject enabled = o.value("effects").toObject();
    for (auto it = enabled.begin(); it != enabled.end(); ++it)
        if (s.enabled.contains(it.key()) && it.value().isBool())
            s.enabled[it.key()] = it.value().toBool();
    const QJsonObject teamColored = o.value("team_colors").toObject();
    for (auto it = teamColored.begin(); it != teamColored.end(); ++it)
        if (s.teamColored.contains(it.key()) && it.value().isBool())
            s.teamColored[it.key()] = it.value().toBool();
    const QJsonObject timing = o.value("timing").toObject();
    for (const Timing& t : timingList())
        if (timing.value(t.key).isDouble())
            s.timing[t.key] = std::clamp(timing.value(t.key).toDouble(), t.min, t.max);
    return s;
}

bool Settings::save(const QString& path, QString* error) const
{
    QJsonObject colorsJson, enabledJson, teamColoredJson, timingJson;
    for (auto it = teamColored.begin(); it != teamColored.end(); ++it)
        teamColoredJson[it.key()] = it.value();
    for (auto it = timing.begin(); it != timing.end(); ++it)
        timingJson[it.key()] = it.value();
    for (auto it = colors.begin(); it != colors.end(); ++it)
        colorsJson[it.key()] = toHex(it.value());
    for (auto it = enabled.begin(); it != enabled.end(); ++it)
        enabledJson[it.key()] = it.value();
    const QJsonObject o{
        {"effects_on", effectsOn},
        {"player", QJsonObject{{"primary_id", primaryId}, {"name", playerName}}},
        {"keyboard", QJsonObject{{"name", deviceName},
                                 {"location", deviceLocation},
                                 {"boost_keys", boostKeys},
                                 {"score_keys", scoreKeys},
                                 {"max_writes_per_second", maxWritesPerSecond},
                                 {"preview_on_keyboard", previewOnKeyboard},
                                 {"after_game", afterGame}}},
        {"game", QJsonObject{{"host", host},
                             {"web_port", webPort},
                             {"tcp_port", tcpPort},
                             {"packet_rate", packetRate},
                             {"file", gameFile}}},
        {"colors", colorsJson},
        {"effects", enabledJson},
        {"team_colors", teamColoredJson},
        {"timing", timingJson},
    };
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

EngineConfig Settings::engineConfig() const
{
    EngineConfig c;
    c.primaryId = primaryId;
    c.name = playerName;
    c.colors = colors;
    c.enabled = enabled;
    c.boostKeys = boostKeys;
    c.scoreKeys = scoreKeys;
    c.timing = timing;
    c.teamColored = teamColored;
    return c;
}

}  // namespace rl
