// Turns Rocket League events into lighting actions. No I/O in here.
#pragma once

#include "Layout.h"
#include "Paint.h"

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <cmath>
#include <optional>
#include <vector>

namespace rl {

constexpr double GOAL_HALF_WIDTH = 893;  // game units
constexpr double CROSSBAR_GOAL_SECONDS = 2.0;  // a goal this soon after a hit is off the bar

struct Step {
    Paint color;
    double seconds;
};

struct Play {
    QString name;
    std::vector<Step> steps;
    int priority = 0;
    bool restart = true;  // false: ignored while the same effect is running
};

struct Action {
    enum Kind { PlayEffect, SetBase, Restore };
    Kind kind = Restore;
    Play play;  // PlayEffect
    Paint base;  // SetBase

    static Action effect(Play p) { return {PlayEffect, std::move(p), {}}; }
    static Action setBase(Paint p) { return {SetBase, {}, std::move(p)}; }
    static Action restore() { return {Restore, {}, {}}; }
    // The effect's name, or "SetBase" / "Restore".
    QString name() const;
};

Play flash(const QString& name, Rgb color, int times, double seconds, int priority,
           const Paint& other = Paint::base());

// leds[n] is the key with digit n, per team. Where the two teams share a key,
// the colours are mixed.
struct ScoreKeys {
    std::vector<int> blue, orange;
};

struct EngineConfig {
    QString primaryId;  // "Steam|7656...|0"; wins over the name
    QString name;  // used without an ID
    QHash<QString, Rgb> colors;
    QHash<QString, bool> enabled;  // missing means on
    QString boostKeys = "function";
    QString scoreKeys = "split";  // "split", "digits" or "numpad"
    QHash<QString, double> timing;  // missing means the default (see timingList)
    QHash<QString, bool> teamColored;  // demolitions in team colours; missing means yes
};

class Engine {
public:
    Engine(const Layout& layout, const EngineConfig& config);

    std::vector<Action> handle(const QString& event, const QJsonObject& data, double now);
    std::vector<Action> disconnected();
    // New settings or keyboard during a match: keeps what it knows about the match.
    std::vector<Action> reconfigure(const Layout& layout, const EngineConfig& config);

    int team() const { return m_team; }  // -1 until the player is found
    const std::optional<Paint>& base() const { return m_base; }
    const Layout& layout() const { return m_layout; }

private:
    void reset();
    bool on(const QString& key) const { return m_config.enabled.value(key, true); }
    bool live() const { return !(m_inGoalReplay || m_ended); }
    bool isMe(const QJsonValue& player) const;
    std::optional<Rgb> teamColor(const QJsonValue& team) const;
    std::optional<Rgb> teamColor(int team) const;
    Rgb color(const QString& key) const { return m_config.colors.value(key, OFF); }
    double timing(const QString& key) const;
    int count(const QString& key) const { return std::max(1, int(std::lround(timing(key)))); }
    Play flashFor(const QString& name, const QString& timingKey, Rgb color, int priority,
                  const Paint& other = Paint::base()) const;
    std::optional<Paint> drawBase() const;
    std::vector<Step> shockwave(Rgb color, const Paint& background, double column,
                                bool fullFlash = true) const;
    void prepareKeys();

    std::vector<Action> onUpdateState(const QJsonObject& data);
    std::vector<Action> onClock(const QJsonObject& data);
    std::vector<Action> checkOvertime(const QJsonObject& data);
    std::vector<Action> onCountdownBegin();
    std::vector<Action> onRoundStarted();
    std::vector<Action> onCrossbarHit(const QJsonObject& data);
    std::vector<Action> onGoalScored(const QJsonObject& data);
    std::vector<Action> onStatfeed(const QJsonObject& data);
    std::vector<Action> onMatchEnded(const QJsonObject& data);

    Layout m_layout;
    EngineConfig m_config;
    QString m_name;  // casefolded
    QString m_primaryId;  // casefolded
    std::vector<int> m_boostLeds;
    ScoreKeys m_scoreKeys;

    double m_now = 0;
    int m_team = -1;
    std::optional<Paint> m_base;
    double m_boost = 0;
    int m_scores[2] = {0, 0};
    bool m_demolished = false;
    std::optional<double> m_lastSecond;
    std::optional<std::pair<double, double>> m_crossbar;  // (time, column) of the last hit
    bool m_overtime = false;
    bool m_inGoalReplay = false;
    bool m_ended = false;  // the game shows highlights after the match
    bool m_savedReplay = false;
    QString m_guid;
};

// Helpers shared with the tests.
void drawBoost(std::vector<Rgb>& frame, const std::vector<int>& leds, double boost, Rgb color);
ScoreKeys scoreKeys(const Layout& layout, const QString& choice);
void drawScores(std::vector<Rgb>& frame, const ScoreKeys& keys, const int scores[2],
                const Rgb colors[2], Rgb tens);
Rgb mix(Rgb color, Rgb other, double amount);

}  // namespace rl
