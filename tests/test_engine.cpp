// The effect engine, ported from tests/test_core.py, plus keyboard layouts.
#include "helpers.h"

using namespace rl;
using namespace t;

namespace {

QHash<QString, bool> noOverlays()
{
    return {{"boost", false}, {"score", false}};
}

Engine plain()
{
    return Engine(cherry(), config(noOverlays()));
}

Engine inMatch()
{
    Engine e = plain();
    e.handle("UpdateState", state(), 0);
    return e;
}

Engine board(const QHash<QString, bool>& enabled = {})
{
    return Engine(cherry(), config(enabled));
}

QJsonObject hit(double x = 0, double y = -5000, double force = 2000)
{
    return {{"BallLocation", QJsonObject{{"X", x}, {"Y", y}, {"Z", 600}}}, {"ImpactForce", force}};
}

std::vector<Rgb> tick(Engine& e, double boost = 0, int blue = 0, int orange = 0,
                      const QJsonObject& me = {})
{
    QJsonObject player = with(ME, {{"bHasCar", true}});
    if (boost)
        player["Boost"] = boost;
    player = with(player, me);
    const QJsonObject game{{"Teams", QJsonArray{QJsonObject{{"TeamNum", 0}, {"Score", blue}},
                                                QJsonObject{{"TeamNum", 1}, {"Score", orange}}}}};
    e.handle("UpdateState", {{"Players", QJsonArray{player}}, {"Game", game}}, 0);
    return e.base() ? e.base()->expand(126) : std::vector<Rgb>();
}

std::vector<Rgb> keys(const std::vector<Rgb>& frame, const std::vector<int>& leds)
{
    std::vector<Rgb> out;
    for (int led : leds)
        out.push_back(frame[led]);
    return out;
}

std::vector<Rgb> functionKeys(const std::vector<Rgb>& frame)
{
    return keys(frame, boostLeds(cherry(), "function"));
}

double meanColumn(const Paint& paint, Rgb background)
{
    const Layout layout = cherry();
    const std::vector<Rgb> frame = paint.expand(126);
    double sum = 0;
    int n = 0;
    for (int i = 0; i < 126; i++) {
        if (frame[i] != background) {
            sum += layout.pos[i].x() - 0.5;
            n++;
        }
    }
    return n ? sum / n : -1;
}

QJsonObject statfeed(const QString& stat, const QJsonValue& main, const QJsonValue& second = {})
{
    return {{"EventName", stat}, {"MainTarget", main}, {"SecondaryTarget", second}};
}

}  // namespace

class TestEngine : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void baseIsSetOnceAndFollowsTeam()
    {
        Engine e = plain();
        auto a = e.handle("UpdateState", state(), 0);
        QCOMPARE(names(a), QStringList{"SetBase"});
        QVERIFY(a[0].base == Paint::of(C("orange")));
        QVERIFY(e.handle("UpdateState", state(), 0).empty());
        a = e.handle("UpdateState", state(0), 0);
        QCOMPARE(names(a), QStringList{"SetBase"});
        QVERIFY(a[0].base == Paint::of(C("blue")));
    }

    void primaryIdWinsOverName()
    {
        Engine e(cherry(), config(noOverlays(), "foe", "Steam|1|0"));
        const QJsonArray players{with(FOE, {{"PrimaryId", "Steam|2|0"}}),
                                 with(ME, {{"PrimaryId", "Steam|1|0"}})};
        const auto a = e.handle("UpdateState", {{"Players", players}}, 0);
        QCOMPARE(names(a), QStringList{"SetBase"});
        QVERIFY(a[0].base == Paint::of(C("orange")));
    }

    void idOnlyLearnsNameForGoals()
    {
        Engine e(cherry(), config({}, "", "Steam|1|0"));
        e.handle("UpdateState", {{"Players", QJsonArray{with(ME, {{"PrimaryId", "Steam|1|0"}})}}}, 0);
        QCOMPARE(names(e.handle("GoalScored", {{"Scorer", ME}}, 0)), QStringList{"my_goal"});
        QCOMPARE(names(e.handle("GoalScored", {{"Scorer", FOE}}, 0)), QStringList{"goal"});
    }

    void goals()
    {
        Engine e = inMatch();
        QCOMPARE(names(e.handle("GoalScored", {{"Scorer", ME}}, 0)), QStringList{"my_goal"});
        const auto a = e.handle("GoalScored", {{"Scorer", FOE}}, 0);
        QCOMPARE(names(a), QStringList{"goal"});
        QVERIFY(a[0].play.steps[0].color == Paint::of(C("blue")));
    }

    void goalReplayDoesNotRepeatEffects()
    {
        Engine e = inMatch();
        e.handle("GoalReplayStart", {}, 0);
        QVERIFY(e.handle("GoalScored", {{"Scorer", ME}}, 0).empty());
        QVERIFY(e.handle("StatfeedEvent", statfeed("Save", ME), 0).empty());
        e.handle("GoalReplayEnd", {}, 0);
        QVERIFY(!e.handle("GoalScored", {{"Scorer", ME}}, 0).empty());
    }

    void stats()
    {
        struct Case {
            const char* stat;
            QJsonValue main, second;
            QStringList expected;
        };
        const std::vector<Case> cases = {
            {"Save", ME, {}, {"save"}},
            {"EpicSave", ME, {}, {"save"}},
            {"Assist", ME, {}, {"assist"}},
            {"Demolish", ME, FOE, {"demo"}},
            {"Demolish", FOE, ME, {"SetBase", "demolished"}},
            {"Save", FOE, {}, {}},
            {"Shot", ME, {}, {}},
        };
        for (const Case& c : cases) {
            Engine e = inMatch();
            QCOMPARE(names(e.handle("StatfeedEvent", statfeed(c.stat, c.main, c.second), 0)),
                     c.expected);
        }
    }

    void matchFlow()
    {
        Engine e = inMatch();
        QCOMPARE(names(e.handle("CountdownBegin", {}, 0)), QStringList{"countdown"});
        QCOMPARE(names(e.handle("RoundStarted", {}, 0)), QStringList{"go"});
        QCOMPARE(names(e.handle("ClockUpdatedSeconds", {{"bOvertime", true}}, 0)),
                 QStringList{"overtime"});
        QVERIFY(e.handle("UpdateState", state(1, true), 0).empty());
        QCOMPARE(names(e.handle("MatchEnded", {{"WinnerTeamNum", 1}}, 0)), QStringList{"win"});
        QCOMPARE(names(e.handle("MatchEnded", {{"WinnerTeamNum", 0}}, 0)), QStringList{"loss"});
        QCOMPARE(names(e.handle("MatchDestroyed", {}, 0)), QStringList{"Restore"});
        const auto a = e.handle("UpdateState", state(), 0);
        QCOMPARE(names(a), QStringList{"SetBase"});
        QVERIFY(a[0].base == Paint::of(C("orange")));
    }

    void countdownFillsTheFourSeconds()
    {
        Engine e = inMatch();
        const Play p = e.handle("CountdownBegin", {}, 0)[0].play;
        double total = 0;
        int flashes = 0;
        for (const Step& s : p.steps) {
            total += s.seconds;
            flashes += s.color == Paint::of(C("countdown"));
        }
        QCOMPARE(total, 4.0);
        QCOMPARE(flashes, 4);
    }

    void crossbarIgnoresRepeatsReplaysAndHighlights()
    {
        Engine e = inMatch();
        QCOMPARE(names(e.handle("CrossbarHit", hit(), 0)), QStringList{"crossbar"});
        QVERIFY(e.handle("CrossbarHit", hit(0, -5000, 150), 0).empty());
        e.handle("GoalReplayStart", {}, 0);
        QVERIFY(e.handle("CrossbarHit", hit(), 0).empty());
        e.handle("GoalReplayEnd", {}, 0);
        e.handle("MatchEnded", {{"WinnerTeamNum", 1}}, 0);
        QVERIFY(e.handle("CrossbarHit", hit(), 0).empty());
        QVERIFY(e.handle("GoalScored", {{"Scorer", ME}}, 0).empty());
        e.handle("CountdownBegin", {}, 0);
        QCOMPARE(names(e.handle("CrossbarHit", hit(), 0)), QStringList{"crossbar"});
    }

    void crossbarWaveStartsAtTheImpact()
    {
        Engine e = inMatch();
        auto column = [&](double x, double y) {
            const Play p = e.handle("CrossbarHit", hit(x, y), 0)[0].play;
            const Paint& frame = p.steps[1].color;
            Q_ASSERT(frame.leds.size() == 126);
            return meanColumn(frame, C("orange"));
        };
        QVERIFY(column(-900, -5000) < 4);
        QVERIFY(column(900, -5000) > 16);
        QVERIFY(column(-900, 5000) > 16);
        const double middle = column(0, 5000);
        QVERIFY(middle > 9 && middle < 11);
    }

    void newMatchGuidResets()
    {
        Engine e = inMatch();
        e.handle("ClockUpdatedSeconds", {{"bOvertime", true}}, 0);
        QCOMPARE(names(e.handle("UpdateState", state(1, true, "B"), 0)),
                 (QStringList{"SetBase", "overtime"}));
    }

    void boostBar()
    {
        const std::vector<std::pair<double, int>> cases = {{0, 0},   {1, 1},   {33, 4},
                                                           {50, 6},  {99, 12}, {100, 12}};
        for (const auto& [boost, lit] : cases) {
            Engine e = board();
            std::vector<Rgb> expected(lit, C("boost"));
            expected.resize(12, OFF);
            QCOMPARE(functionKeys(tick(e, boost)), expected);
        }
    }

    void scoreKeys()
    {
        Engine e = board();
        const std::vector<Rgb> frame = tick(e, 0, 3, 12);
        const std::vector<Rgb> digits = keys(frame, digitLeds(cherry()));
        const std::vector<Rgb> numpad = keys(frame, numpadLeds(cherry()));
        for (int n = 0; n < 10; n++) {
            QCOMPARE(digits[n], n == 3 ? C("blue") : OFF);
            QCOMPARE(numpad[n], n == 1 ? C("score_tens") : n == 2 ? C("orange") : OFF);
        }
        QCOMPARE(frame[100], C("orange"));
    }

    void boostFadesTheWholeDevice()
    {
        DeviceInfo d;
        d.name = "Light bar";
        ZoneInfo z;
        z.count = 1;
        d.zones.push_back(z);
        const Layout bar = buildLayout(d);
        QCOMPARE(defaultBoostKeys(bar), QString("fade"));
        EngineConfig c = config({{"score", false}});
        c.boostKeys = "fade";
        Engine e(bar, c);
        auto shown = [&](double boost, const QJsonObject& me = {}) {
            return tick(e, boost, 0, 0, me).empty() ? OFF : e.base()->expand(1)[0];
        };
        QCOMPARE(shown(0), C("orange"));
        QCOMPARE(shown(100), C("boost"));
        QCOMPARE(shown(47), mix(C("boost"), C("orange"), 0.5));  // in tenths
        QVERIFY(e.handle("UpdateState",
                         {{"Players", QJsonArray{with(ME, {{"bHasCar", true}, {"Boost", 49}})}},
                          {"Game", QJsonObject{}}},
                         0)
                    .empty());  // still half: nothing to write
        e.handle("StatfeedEvent", statfeed("Demolish", FOE, ME), 0);
        QCOMPARE(e.base()->expand(1)[0], OFF);  // dark, no boost
    }

    void scoreOnOneRowMixesSharedKeys()
    {
        for (const QString& where : {QString("digits"), QString("numpad")}) {
            EngineConfig c = config();
            c.scoreKeys = where;
            Engine e(cherry(), c);
            const std::vector<int> leds =
                where == "digits" ? digitLeds(cherry()) : numpadLeds(cherry());
            const std::vector<int> other =
                where == "digits" ? numpadLeds(cherry()) : digitLeds(cherry());
            std::vector<Rgb> row = keys(tick(e, 0, 2, 3), leds);
            QCOMPARE(row[2], C("blue"));
            QCOMPARE(row[3], C("orange"));
            QCOMPARE(keys(tick(e, 0, 2, 3), other)[0], C("orange"));  // left as the base
            row = keys(tick(e, 0, 2, 2), leds);
            QCOMPARE(row[2], mix(C("blue"), C("orange"), 0.5));
            QCOMPARE(row[3], OFF);  // unused score keys are dark
            QCOMPARE(row[0], OFF);
        }
    }

    void sameScoreOfBlueAndRedGivesPurple()
    {
        std::vector<Rgb> frame(10, 0x123456);
        const ScoreKeys keys{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}};
        const int scores[2] = {11, 1};
        const Rgb colors[2] = {0x0000FF, 0xFF0000};
        drawScores(frame, keys, scores, colors, 0xFFFFFF);
        // Key 1 has blue's tens (white), blue's units (blue) and red's units.
        QCOMPARE(frame[1], Rgb(0xAA55AA));
        const int tie[2] = {4, 4};
        drawScores(frame, keys, tie, colors, 0xFFFFFF);
        QCOMPARE(frame[4], Rgb(0x800080));
        QCOMPARE(frame[1], OFF);
    }

    void demolitionsCanHaveTheirOwnColour()
    {
        EngineConfig c = config(noOverlays());
        c.teamColored["demo"] = false;
        Engine e(cherry(), c);
        e.handle("UpdateState", state(), 0);
        auto demo = [&](const QJsonValue& main, const QJsonValue& second) {
            return e.handle("StatfeedEvent", statfeed("Demolish", main, second), 0);
        };
        QVERIFY(demo(ME, FOE).back().play.steps[0].color == Paint::of(C("demo")));
        QVERIFY(demo(FOE, ME).back().play.steps[0].color == Paint::of(C("orange")));
    }

    void timingsChangeTheEffects()
    {
        EngineConfig c = config(noOverlays());
        c.timing["goal_flashes"] = 6;
        c.timing["goal_seconds"] = 0.5;
        c.timing["countdown_flashes"] = 2;
        c.timing["crossbar_waves"] = 1;
        c.timing["crossbar_min_force"] = 2500;
        c.timing["loss_seconds"] = 1.5;
        Engine e(cherry(), c);
        e.handle("UpdateState", state(), 0);
        const Play goal = e.handle("GoalScored", {{"Scorer", FOE}}, 0).back().play;
        QCOMPARE(int(goal.steps.size()), 12);
        QCOMPARE(goal.steps[0].seconds, 0.5);
        const Play countdown = e.handle("CountdownBegin", {}, 0).back().play;
        QCOMPARE(int(countdown.steps.size()), 4);
        QCOMPARE(countdown.steps[0].seconds, 1.0);  // still 4 seconds in all
        QVERIFY(e.handle("CrossbarHit", hit(0, -5000, 2000), 0).empty());
        const Play wave = e.handle("CrossbarHit", hit(0, -5000, 2600), 0).back().play;
        QCOMPARE(int(wave.steps.size()), 6);  // one flash, one wave
        QCOMPARE(e.handle("MatchEnded", {{"WinnerTeamNum", 0}}, 0).back().play.steps[0].seconds,
                 1.5);
    }

    void baseOnlyChangesWhenSomethingVisibleChanges()
    {
        Engine e = board();
        tick(e, 50);
        const QJsonObject data{
            {"Players", QJsonArray{with(ME, {{"bHasCar", true}, {"Boost", 49}})}},
            {"Game", QJsonObject{}}};
        QVERIFY(e.handle("UpdateState", data, 0).empty());
    }

    void darkWhileDemolished()
    {
        Engine e = board();
        tick(e, 50);
        QCOMPARE(names(e.handle("StatfeedEvent", statfeed("Demolish", FOE, ME), 0)),
                 (QStringList{"SetBase", "demolished"}));
        QCOMPARE(tick(e, 0, 0, 0, {{"bHasCar", false}})[100], OFF);
        QCOMPARE(tick(e, 0, 0, 0, {{"bDemolished", true}})[100], OFF);
        QCOMPARE(tick(e, 33)[100], C("orange"));
    }

    void demolitionFlashesInTheVictimsColour()
    {
        Engine e = inMatch();
        auto demo = [&](const QJsonValue& main, const QJsonValue& second) {
            return e.handle("StatfeedEvent", statfeed("Demolish", main, second), 0);
        };
        QVERIFY(demo(ME, FOE).back().play.steps[0].color == Paint::of(C("blue")));
        QVERIFY(demo(FOE, ME).back().play.steps[0].color == Paint::of(C("orange")));
        QVERIFY(demo(FOE, QJsonObject{{"Name", "Mate"}, {"TeamNum", 1}}).empty());
        QVERIFY(demo(ME, QJsonValue()).empty());
    }

    void goalOffTheCrossbar()
    {
        Engine e = inMatch();
        auto goalAfterHit = [&](double seconds, const QJsonObject& scorer) {
            e.handle("CrossbarHit", hit(-893), 100);
            e.handle("BallHit", {}, 100.1);
            return e.handle("GoalScored", {{"Scorer", scorer}}, 100 + seconds);
        };
        const auto a = goalAfterHit(0.5, ME);
        QCOMPARE(names(a), QStringList{"crossbar_goal"});
        const Play& p = a[0].play;
        QCOMPARE(p.priority, 3);
        QCOMPARE(int(p.steps.size()), 15);
        const std::vector<Rgb> frame = p.steps[1].color.expand(126);
        QVERIFY(std::count(frame.begin(), frame.end(), C("crossbar_goal")) > 0);
        const Layout layout = cherry();
        for (int i = 0; i < 126; i++)
            if (frame[i] != C("orange"))
                QVERIFY(layout.pos[i].x() - 0.5 < 10);
        QCOMPARE(names(goalAfterHit(3, ME)), QStringList{"my_goal"});
        QCOMPARE(names(goalAfterHit(0.5, FOE)), QStringList{"goal"});
        QCOMPARE(names(e.handle("GoalScored", {{"Scorer", ME}}, 100.5)), QStringList{"my_goal"});
    }

    void crossbarIsOneFlashThenThreeWaves()
    {
        Engine e = inMatch();
        const Play p = e.handle("CrossbarHit", hit(), 0)[0].play;
        QVERIFY(p.steps[0].color == Paint::of(C("crossbar")));
        QCOMPARE(int(p.steps.size()), 16);
        for (size_t i = 1; i < p.steps.size(); i++) {
            QVERIFY(p.steps[i].color != Paint::of(C("crossbar")));
            if (i > 5)
                QVERIFY(p.steps[i].color == p.steps[i - 5].color);
        }
        QVERIFY(!p.restart);
    }

    void finalSeconds()
    {
        Engine e = inMatch();
        auto clock = [&](int second, bool overtime = false) {
            QJsonObject data{{"TimeSeconds", second}};
            if (overtime)
                data["bOvertime"] = true;
            return e.handle("ClockUpdatedSeconds", data, 0);
        };
        QVERIFY(clock(11).empty());
        QVERIFY(clock(0).empty());
        QVERIFY(clock(10)[0].play.steps[0].color == Paint::of(C("final_seconds")));
        QVERIFY(clock(3)[0].play.steps[0].color == Paint::of(C("final_three")));
        QVERIFY(clock(3).empty());
        QCOMPARE(names(clock(5, true)), QStringList{"overtime"});
    }

    void overlaysWithoutTeamColour()
    {
        Engine e = board({{"team_base", false}});
        const std::vector<Rgb> frame = tick(e, 100);
        QCOMPARE(functionKeys(frame)[0], C("boost"));
        QCOMPARE(frame[100], OFF);
        Engine off = board({{"team_base", false}, {"boost", false}, {"score", false}});
        tick(off);
        QVERIFY(!off.base());
    }

    void savedReplayIsIgnored()
    {
        Engine e = inMatch();
        QCOMPARE(names(e.handle("ReplayCreated", {}, 0)), QStringList{"Restore"});
        QVERIFY(e.handle("UpdateState", state(), 0).empty());
        e.handle("MatchDestroyed", {}, 0);
        QVERIFY(!e.handle("UpdateState", state(), 0).empty());
    }

    void badInputIsHarmless()
    {
        const QStringList events = {"UpdateState", "GoalScored", "StatfeedEvent", "MatchEnded",
                                    "ClockUpdatedSeconds", "CrossbarHit", "Unknown", "",
                                    "__init__"};
        const QList<QJsonObject> data = {
            {}, json(R"({"Players": null, "Game": 3})"), json(R"({"Players": [null, 1]})"),
            json(R"({"Scorer": "x", "MainTarget": []})"),
            json(R"({"Players": [{"Name": 3, "TeamNum": "1"}], "Game": {"Teams": [1, null]}})")};
        for (const QString& event : events) {
            for (const QJsonObject& d : data) {
                Engine e = plain();
                QVERIFY2(e.handle(event, d, 0).empty(), qPrintable(event));
            }
        }
    }

    void disabledEffects()
    {
        Engine e(cherry(), config(allOff()));
        const std::vector<std::pair<QString, QJsonObject>> events = {
            {"UpdateState", state(1, true)},
            {"GoalScored", {{"Scorer", ME}}},
            {"CountdownBegin", {}},
            {"MatchEnded", {{"WinnerTeamNum", 1}}},
            {"StatfeedEvent", statfeed("Save", ME)}};
        for (const auto& [event, data] : events)
            QVERIFY(e.handle(event, data, 0).empty());
    }

    void reconfigureKeepsTheMatch()
    {
        Engine e = inMatch();
        EngineConfig c = config(noOverlays());
        QVERIFY(e.reconfigure(cherry(), c).empty());
        c.colors["orange"] = 0x123456;
        auto a = e.reconfigure(cherry(), c);
        QCOMPARE(names(a), QStringList{"SetBase"});
        QVERIFY(a[0].base == Paint::of(0x123456));
        c.name = "someone else";
        QCOMPARE(names(e.reconfigure(cherry(), c)), QStringList{"Restore"});
        QVERIFY(e.team() < 0);
    }

    void reconfigureKeepsThePlayerFoundByTheirId()
    {
        // The engine learns the name from the game; that is not a new player.
        Engine e(cherry(), config({}, "", "Steam|1|0"));
        e.handle("UpdateState",
                 {{"Players", QJsonArray{with(ME, {{"PrimaryId", "Steam|1|0"}})}}}, 0);
        QCOMPARE(e.team(), 1);
        EngineConfig c = config({}, "", "Steam|1|0");
        c.colors["orange"] = 0x00FF00;
        QCOMPARE(names(e.reconfigure(cherry(), c)), QStringList{"SetBase"});
        QCOMPARE(e.team(), 1);
        QCOMPARE(names(e.handle("GoalScored", {{"Scorer", ME}}, 0)), QStringList{"my_goal"});
    }

    // --- the recorded match ---------------------------------------------------

    void recordedMatchGivesTheRightEffects()
    {
        EngineConfig c = config({}, "", "Steam|76561190000000001|0");
        Engine e(cherry(), c);
        QStringList seen;
        double now = 0;
        for (const auto& [event, data] : recording())
            seen << names(e.handle(event, data, now += 0.1));
        for (const char* name : {"my_goal", "goal", "demo", "crossbar", "crossbar_goal",
                                 "countdown", "go", "final_seconds", "win", "Restore"})
            QVERIFY2(seen.contains(name), name);
        QCOMPARE(seen.count("final_seconds"), 10);
        QCOMPARE(seen.count("win"), 1);
    }

    void unknownPlayerGetsNoOwnGoals()
    {
        Engine e(cherry(), config({}, "", ""));
        QStringList seen;
        for (const auto& [event, data] : recording())
            seen << names(e.handle(event, data, 0));
        QVERIFY(!seen.contains("my_goal"));
        QVERIFY(seen.contains("goal"));
    }

    // --- layouts ----------------------------------------------------------------

    void cherryLayout()
    {
        const Layout l = cherry();
        QCOMPARE(l.ledCount, 126);
        QCOMPARE(l.width, 21.0);
        QCOMPARE(l.height, 6.0);
        QCOMPARE(int(l.rows.size()), 6);
        QVERIFY(l.keysFromTable);
        QCOMPARE(l.led("F1"), 12);
        QCOMPARE(l.pos[12], QPointF(2.5, 0.5));
        QCOMPARE(l.labels[12], QString("F1"));
        QVERIFY(!l.placed(6));  // not in OpenRGB's matrix
        const auto choices = boostChoices(l);
        QCOMPARE(choices[0].id, QString("function"));
        QCOMPARE(choices[1].id, QString("digits"));
        QCOMPARE(int(choices.size()), 2 + 6 + 1);  // and "fade"
        QCOMPARE(choices.back().id, QString("fade"));
        QVERIFY(boostLeds(l, "fade").empty());
        QCOMPARE(defaultBoostKeys(l), QString("function"));
        QCOMPARE(int(boostLeds(l, "row:5").size()), int(l.rows[5].size()));
        QCOMPARE(boostLeds(l, "nonsense"), boostLeds(l, "function"));
    }

    void namedKeyboardWithoutNumpad()
    {
        // A tenkeyless keyboard that names its keys, as most OpenRGB drivers do.
        const QStringList rows[3] = {
            {"Escape", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"},
            {"`", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "="},
            {"Tab", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]"}};
        DeviceInfo d;
        d.name = "Some TKL";
        ZoneInfo z;
        z.type = 2;
        z.matrixWidth = 13;
        z.matrixHeight = 3;
        for (const QStringList& row : rows) {
            for (const QString& key : row) {
                z.matrix.push_back(unsigned(d.ledNames.size()));
                d.ledNames << "Key: " + key;
            }
        }
        z.count = d.ledNames.size();
        d.zones.push_back(z);
        ZoneInfo logo;
        logo.name = "Logo";
        logo.type = 0;
        logo.start = z.count;
        logo.count = 1;
        d.zones.push_back(logo);
        d.ledNames << "Logo";

        const Layout l = buildLayout(d);
        QVERIFY(!l.keysFromTable);
        QCOMPARE(l.height, 4.0);  // the logo gets a row of its own
        QVERIFY(l.placed(l.ledCount - 1));
        const std::vector<int> numpad = numpadLeds(l);
        QCOMPARE(numpad[1], l.led("Q"));
        QCOMPARE(numpad[0], l.led("P"));
        QCOMPARE(l.labels[l.led("Escape")], QString("Esc"));

        Engine e(l, config());
        e.handle("UpdateState", state(), 0);
        QVERIFY(e.base());
        QCOMPARE(int(e.base()->leds.size()), l.ledCount);
        QCOMPARE(names(e.handle("CrossbarHit", hit(), 0)), QStringList{"crossbar"});
    }

    void ledStripWorksToo()
    {
        DeviceInfo d;
        d.name = "Strip";
        for (int i = 0; i < 30; i++)
            d.ledNames << QString("LED %1").arg(i);
        ZoneInfo z;
        z.type = 1;
        z.count = 30;
        d.zones.push_back(z);
        const Layout l = buildLayout(d);
        QCOMPARE(l.width, 30.0);
        QCOMPARE(int(boostLeds(l, "function").size()), 30);
        QCOMPARE(int(boostChoices(l).size()), 2);  // the row, or a fade
        QCOMPARE(defaultBoostKeys(l), QString("row:0"));
        Engine e(l, config());
        e.handle("UpdateState", state(), 0);
        const auto a = e.handle("CrossbarHit", hit(), 0);
        QCOMPARE(int(a[0].play.steps[1].color.leds.size()), 30);
    }

    // --- previews -----------------------------------------------------------------

    void everyEffectHasAPreviewThatShowsIt()
    {
        const QHash<QString, QStringList> expected = {
            {"team_base", {"SetBase"}},  {"goal", {"my_goal", "goal"}},
            {"save", {"save"}},          {"assist", {"assist"}},
            {"demo", {"demo"}},          {"demolished", {"demolished"}},
            {"countdown", {"countdown", "go"}},
            {"crossbar", {"crossbar", "crossbar_goal"}},
            {"overtime", {"overtime"}},  {"final_seconds", {"final_seconds"}},
            {"match_end", {"win", "loss"}},
            {"boost", {"SetBase"}},      {"score", {"SetBase"}},
        };
        for (const EffectInfo& effect : effectList()) {
            QVERIFY2(expected.contains(effect.key), qPrintable(effect.key));
            EngineConfig c = config({}, "", PREVIEW_PLAYER_ID);
            Engine e(cherry(), c);
            const Preview p = previewFor(effect.key);
            QStringList seen;
            for (const ScriptEvent& ev : p.events) {
                QVERIFY(ev.at <= p.length);
                seen << names(e.handle(ev.event, ev.data, ev.at));
            }
            for (const QString& name : expected[effect.key])
                QVERIFY2(seen.contains(name), qPrintable(effect.key + ": " + name));
        }
        Engine e(cherry(), config({}, "", PREVIEW_PLAYER_ID));
        QStringList seen;
        for (const ScriptEvent& ev : previewFor("boost").events)
            seen << names(e.handle(ev.event, ev.data, ev.at));
        QVERIFY(seen.count("SetBase") >= 12);  // the bar fills key by key
    }

    void colourHelpers()
    {
        Rgb c;
        QVERIFY(parseHex("ff5000", &c));
        QCOMPARE(c, Rgb(0xFF5000));
        QCOMPARE(toHex(0x00A0FF), QString("00A0FF"));
        QVERIFY(!parseHex("#FFF", &c));
        QVERIFY(!parseHex("GGGGGG", &c));
        QCOMPARE(mix(0xFF0000, 0x0000FF, 1), Rgb(0xFF0000));
        QCOMPARE(mix(0xFF0000, 0x0000FF, 0), Rgb(0x0000FF));
    }
};

QTEST_GUILESS_MAIN(TestEngine)
#include "test_engine.moc"
