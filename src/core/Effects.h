// The effects as the user sees them: names, colours, defaults, previews.
#pragma once

#include "Paint.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <utility>
#include <vector>

namespace rl {

struct ColorSlot {
    QString key;  // in the settings, e.g. "crossbar_goal"
    QString label;  // e.g. "Goal off the bar"
};

struct EffectInfo {
    QString key;  // in the settings, e.g. "crossbar"
    QString name;
    QString description;
    std::vector<ColorSlot> colors;
};

const std::vector<EffectInfo>& effectList();
const std::vector<std::pair<QString, Rgb>>& defaultColors();

// Effects that can flash in the team colours instead of a colour of their own.
const QStringList& teamColorEffects();

// A number behind an effect, such as how often it flashes. Shown under "Advanced".
struct Timing {
    QString key;  // in the settings, e.g. "goal_flashes"
    QString effect;  // the effect it belongs to
    QString label;
    double value;  // the default
    double min, max, step;
    int decimals;  // 0 for a count
    QString suffix;
};

const std::vector<Timing>& timingList();
// The default, or 0 for an unknown key.
double defaultTiming(const QString& key);

// A preview is a short, made-up match, fed to an engine of its own.
struct ScriptEvent {
    double at;  // seconds after the start
    QString event;
    QJsonObject data;
};

struct Preview {
    std::vector<ScriptEvent> events;
    double length = 0;  // seconds
};

extern const char* const PREVIEW_PLAYER_ID;
Preview previewFor(const QString& effect);

}  // namespace rl
