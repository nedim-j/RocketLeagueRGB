#include "Effects.h"

#include <QJsonArray>

namespace rl {

const char* const PREVIEW_PLAYER_ID = "Preview|1|0";

const std::vector<EffectInfo>& effectList()
{
    static const std::vector<EffectInfo> effects = {
        {"team_base", "Team colour", "Your team's colour on the whole keyboard during a match.",
         {{"blue", "Blue team"}, {"orange", "Orange team"}}},
        {"goal", "Goals",
         "Flashes in the colour of the team that scored. When you score, it flashes in your own "
         "colour.",
         {{"own_goal_scored", "You score"}}},
        {"save", "Saves", "Two short flashes when you make a save.", {{"save", "Save"}}},
        {"assist", "Assists", "Two short flashes when you get an assist.", {{"assist", "Assist"}}},
        {"demo", "Demolitions",
         "Flashes when you demolish a car: in that car's team colour, or in a colour of your "
         "own.",
         {{"demo", "Demolition"}}},
        {"demolished", "You are demolished",
         "Flashes in your team colour, or a colour of your own. Then stays dark until you "
         "respawn.",
         {{"demolished", "Demolished"}}},
        {"countdown", "Kickoff countdown", "Four flashes before kickoff, then one at GO.",
         {{"countdown", "Countdown"}, {"go", "GO"}}},
        {"crossbar", "Crossbar and posts",
         "A flash, then waves running out from where the ball hit. If your team scores off the "
         "bar, the waves turn into the goal colour.",
         {{"crossbar", "Hit"}, {"crossbar_goal", "Goal off the bar"}}},
        {"overtime", "Overtime", "Three flashes when overtime starts.", {{"overtime", "Overtime"}}},
        {"final_seconds", "Last 10 seconds",
         "One short pulse per second. The last three have their own colour.",
         {{"final_seconds", "10 to 4"}, {"final_three", "3 to 1"}}},
        {"match_end", "Win or loss", "Flashes when you win. A steady colour when you lose.",
         {{"win", "Win"}, {"loss", "Loss"}}},
        {"boost", "Boost bar", "How much boost you have, as a bar on a row of keys.",
         {{"boost", "Boost"}}},
        {"score", "Score",
         "Each team's goals on a row of number keys. When both land on the same key, it shows "
         "a mix of the two colours. From 10 goals on, the tens digit has its own colour.",
         {{"score_tens", "Tens"}}},
    };
    return effects;
}

const std::vector<std::pair<QString, Rgb>>& defaultColors()
{
    static const std::vector<std::pair<QString, Rgb>> colors = {
        {"blue", 0x0040FF},          {"orange", 0xFF5000},        {"own_goal_scored", 0xFFFFFF},
        {"crossbar", 0xFF0000},      {"crossbar_goal", 0x00FF00}, {"save", 0x00FFC0},
        {"assist", 0xFFD000},        {"countdown", 0xFFFFFF},     {"go", 0x00FF00},
        {"overtime", 0xFF00A0},      {"final_seconds", 0xFFD000}, {"final_three", 0xFF0000},
        {"boost", 0xFFFF00},         {"score_tens", 0xFFFFFF},    {"win", 0x00FF00},
        {"loss", 0x600000},          {"demo", 0xFF0000},          {"demolished", 0x800000},
    };
    return colors;
}

const QStringList& teamColorEffects()
{
    static const QStringList effects = {"demo", "demolished"};
    return effects;
}

const std::vector<Timing>& timingList()
{
    static const QString s = " s";
    static const std::vector<Timing> timings = {
        {"goal_flashes", "goal", "Flashes", 3, 1, 10, 1, 0, {}},
        {"goal_seconds", "goal", "Each flash", 0.35, 0.1, 2, 0.05, 2, s},
        {"my_goal_flashes", "goal", "Flashes when you score", 5, 1, 10, 1, 0, {}},
        {"my_goal_seconds", "goal", "Each flash when you score", 0.25, 0.1, 2, 0.05, 2, s},
        {"save_flashes", "save", "Flashes", 2, 1, 10, 1, 0, {}},
        {"save_seconds", "save", "Each flash", 0.25, 0.1, 2, 0.05, 2, s},
        {"assist_flashes", "assist", "Flashes", 2, 1, 10, 1, 0, {}},
        {"assist_seconds", "assist", "Each flash", 0.25, 0.1, 2, 0.05, 2, s},
        {"demo_flashes", "demo", "Flashes", 3, 1, 10, 1, 0, {}},
        {"demo_seconds", "demo", "Each flash", 0.25, 0.1, 2, 0.05, 2, s},
        {"demolished_flashes", "demolished", "Flashes", 3, 1, 10, 1, 0, {}},
        {"demolished_seconds", "demolished", "Each flash", 0.25, 0.1, 2, 0.05, 2, s},
        // The 4 seconds to kickoff are shared out between the flashes.
        {"countdown_flashes", "countdown", "Flashes in the 4 seconds", 4, 1, 8, 1, 0, {}},
        {"go_seconds", "countdown", "GO length", 0.8, 0.1, 3, 0.1, 1, s},
        {"crossbar_waves", "crossbar", "Waves", 3, 1, 6, 1, 0, {}},
        {"crossbar_wave_seconds", "crossbar", "Each wave", 0.75, 0.3, 2.5, 0.05, 2, s},
        {"crossbar_min_force", "crossbar", "Ignore hits softer than", 300, 0, 3000, 50, 0, {}},
        {"overtime_flashes", "overtime", "Flashes", 3, 1, 10, 1, 0, {}},
        {"overtime_seconds", "overtime", "Each flash", 0.4, 0.1, 2, 0.05, 2, s},
        {"final_seconds_pulse", "final_seconds", "Pulse length", 0.3, 0.1, 0.9, 0.05, 2, s},
        {"win_flashes", "match_end", "Flashes for a win", 6, 1, 20, 1, 0, {}},
        {"win_seconds", "match_end", "Each flash", 0.4, 0.1, 2, 0.05, 2, s},
        {"loss_seconds", "match_end", "Loss colour for", 4, 0.5, 10, 0.5, 1, s},
    };
    return timings;
}

double defaultTiming(const QString& key)
{
    for (const Timing& t : timingList())
        if (t.key == key)
            return t.value;
    return 0;
}

namespace {

QJsonObject me(int team = 1)
{
    return {{"Name", "You"}, {"PrimaryId", PREVIEW_PLAYER_ID}, {"Shortcut", 1}, {"TeamNum", team}};
}

QJsonObject foe()
{
    return {{"Name", "Opponent"}, {"PrimaryId", "Preview|2|0"}, {"Shortcut", 2}, {"TeamNum", 0}};
}

struct State {
    int team = 1;
    double boost = 45;
    int blue = 1;
    int orange = 2;
    bool demolished = false;
};

QJsonObject update(const State& s)
{
    QJsonObject player = me(s.team);
    if (s.demolished)
        player["bDemolished"] = true;
    else
        player["bHasCar"] = true;
    if (s.boost > 0)  // the game leaves out zeros
        player["Boost"] = s.boost;
    QJsonArray teams = {QJsonObject{{"TeamNum", 0}, {"Score", s.blue}},
                        QJsonObject{{"TeamNum", 1}, {"Score", s.orange}}};
    return {{"MatchGuid", "preview"},
            {"Players", QJsonArray{foe(), player}},
            {"Game", QJsonObject{{"Teams", teams}, {"bOvertime", false}}}};
}

QJsonObject stat(const QString& name, const QJsonObject& main, const QJsonObject& second = {})
{
    QJsonObject data{{"EventName", name}, {"MainTarget", main}};
    if (!second.isEmpty())
        data["SecondaryTarget"] = second;
    return data;
}

QJsonObject crossbar(double x)
{
    return {{"BallLocation", QJsonObject{{"X", x}, {"Y", -5000}, {"Z", 600}}},
            {"ImpactForce", 2000}};
}

}  // namespace

Preview previewFor(const QString& effect)
{
    Preview p;
    auto at = [&](double t, const QString& event, const QJsonObject& data = {}) {
        p.events.push_back({t, event, data});
    };
    at(0, "UpdateState", update({}));
    if (effect == "team_base") {
        State blue;
        blue.team = 0;
        at(1.5, "UpdateState", update(blue));
        p.length = 3;
    } else if (effect == "goal") {
        at(0.3, "GoalScored", {{"Scorer", me()}});
        at(3.0, "GoalScored", {{"Scorer", foe()}});
        p.length = 5.5;
    } else if (effect == "save" || effect == "assist") {
        at(0.3, "StatfeedEvent", stat(effect == "save" ? "Save" : "Assist", me()));
        p.length = 1.8;
    } else if (effect == "demo") {
        at(0.3, "StatfeedEvent", stat("Demolish", me(), foe()));
        p.length = 2;
    } else if (effect == "demolished") {
        State down;
        down.demolished = true;
        at(0.3, "StatfeedEvent", stat("Demolish", foe(), me()));
        at(0.5, "UpdateState", update(down));
        at(3.0, "UpdateState", update({}));
        p.length = 4;
    } else if (effect == "countdown") {
        at(0.3, "CountdownBegin");
        at(4.3, "RoundStarted");
        p.length = 5.5;
    } else if (effect == "crossbar") {
        at(0.3, "CrossbarHit", crossbar(-600));
        at(3.3, "CrossbarHit", crossbar(600));
        at(3.8, "GoalScored", {{"Scorer", me()}});
        p.length = 6.4;
    } else if (effect == "overtime") {
        at(0.3, "ClockUpdatedSeconds", {{"TimeSeconds", 0}, {"bOvertime", true}});
        p.length = 3;
    } else if (effect == "final_seconds") {
        for (int i = 0; i < 10; i++)
            at(0.3 + i, "ClockUpdatedSeconds", {{"TimeSeconds", 10 - i}, {"bOvertime", false}});
        p.length = 10.8;
    } else if (effect == "match_end") {
        at(0.3, "MatchEnded", {{"WinnerTeamNum", 1}});
        at(5.3, "MatchEnded", {{"WinnerTeamNum", 0}});
        p.length = 9.5;
    } else if (effect == "boost") {
        for (int i = 0; i <= 40; i++) {
            State s;
            s.boost = i <= 20 ? i * 5 : (40 - i) * 5;
            at(0.1 * i, "UpdateState", update(s));
        }
        p.length = 4.5;
    } else if (effect == "score") {
        const int scores[][2] = {{0, 0}, {1, 0}, {1, 1}, {2, 1}, {3, 1}, {3, 3}, {3, 10}, {3, 13}};
        double t = 0;
        for (const auto& s : scores) {
            State state;
            state.blue = s[0];
            state.orange = s[1];
            at(t, "UpdateState", update(state));
            t += 0.8;
        }
        p.length = t + 0.8;
    } else {
        p.length = 1.5;
    }
    return p;
}

}  // namespace rl
