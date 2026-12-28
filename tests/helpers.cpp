#include "helpers.h"

#include <QFile>

namespace t {

const QJsonObject ME{{"Name", "Me"}, {"Shortcut", 1}, {"TeamNum", 1}};
const QJsonObject FOE{{"Name", "Foe"}, {"Shortcut", 2}, {"TeamNum", 0}};

rl::Layout cherry()
{
    return rl::buildLayout(rl::referenceKeyboard());
}

rl::Rgb C(const char* key)
{
    return colors().value(key);
}

QHash<QString, rl::Rgb> colors()
{
    QHash<QString, rl::Rgb> c;
    for (const auto& [key, color] : rl::defaultColors())
        c[key] = color;
    return c;
}

QHash<QString, bool> allOff()
{
    QHash<QString, bool> off;
    for (const rl::EffectInfo& e : rl::effectList())
        off[e.key] = false;
    return off;
}

rl::EngineConfig config(const QHash<QString, bool>& enabled, const QString& name,
                        const QString& primaryId)
{
    rl::EngineConfig c;
    c.name = name;
    c.primaryId = primaryId;
    c.colors = colors();
    c.enabled = enabled;
    return c;
}

QJsonObject with(QJsonObject object, const QJsonObject& extra)
{
    for (auto it = extra.begin(); it != extra.end(); ++it)
        object[it.key()] = it.value();
    return object;
}

QJsonObject state(int team, bool overtime, const QString& guid)
{
    return {{"MatchGuid", guid},
            {"Players", QJsonArray{FOE, with(ME, {{"TeamNum", team}})}},
            {"Game", QJsonObject{{"bOvertime", overtime}}}};
}

QJsonObject json(const char* text)
{
    return QJsonDocument::fromJson(text).object();
}

QStringList names(const std::vector<rl::Action>& actions)
{
    QStringList out;
    for (const rl::Action& a : actions)
        out << a.name();
    return out;
}

std::vector<std::pair<QString, QJsonObject>> recording()
{
    QFile file(QStringLiteral(RLRGB_TEST_DATA) + "/bot_match.jsonl");
    if (!file.open(QIODevice::ReadOnly))
        qFatal("bot_match.jsonl not found");
    std::vector<std::pair<QString, QJsonObject>> out;
    for (const QByteArray& line : file.readAll().split('\n')) {
        if (line.trimmed().isEmpty())
            continue;
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        out.emplace_back(o.value("Event").toString(), o.value("Data").toObject());
    }
    return out;
}

}  // namespace t
