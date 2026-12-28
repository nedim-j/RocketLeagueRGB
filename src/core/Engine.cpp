#include "Engine.h"

#include "Effects.h"

#include <QJsonArray>
#include <cmath>

namespace rl {

namespace {

double number(const QJsonValue& value)
{
    if (value.isDouble())
        return value.toDouble();
    if (value.isBool())  // true counts as 1
        return value.toBool() ? 1 : 0;
    return 0;
}

QString text(const QJsonValue& value)
{
    if (value.isString())
        return value.toString();
    if (value.isDouble())
        return QString::number(value.toDouble());
    return QString();
}

bool isTrue(const QJsonValue& value)
{
    return value.isBool() && value.toBool();
}

// 0 or 1 if the value is a team number, else -1.
int teamNumber(const QJsonValue& value)
{
    if (!value.isDouble())
        return -1;
    const double team = value.toDouble();
    return team == 0 ? 0 : team == 1 ? 1 : -1;
}

}  // namespace

QString Action::name() const
{
    switch (kind) {
    case PlayEffect:
        return play.name;
    case SetBase:
        return "SetBase";
    case Restore:
        break;
    }
    return "Restore";
}

Play flash(const QString& name, Rgb color, int times, double seconds, int priority,
           const Paint& other)
{
    Play play{name, {}, priority, true};
    for (int i = 0; i < times; i++) {
        play.steps.push_back({Paint::of(color), seconds});
        play.steps.push_back({other, seconds});
    }
    return play;
}

Rgb mix(Rgb color, Rgb other, double amount)
{
    Rgb out = 0;
    for (int shift : {16, 8, 0}) {
        const double a = (color >> shift) & 0xFF, b = (other >> shift) & 0xFF;
        out |= Rgb(std::lround(a * amount + b * (1 - amount))) << shift;
    }
    return out;
}

void drawBoost(std::vector<Rgb>& frame, const std::vector<int>& leds, double boost, Rgb color)
{
    const int lit = int(std::ceil(std::clamp(boost, 0.0, 100.0) / 100 * leds.size()));
    for (int i = 0; i < int(leds.size()); i++)
        if (leds[i] >= 0 && leds[i] < int(frame.size()))
            frame[leds[i]] = i < lit ? color : OFF;
}

ScoreKeys scoreKeys(const Layout& layout, const QString& choice)
{
    if (choice == "digits")
        return {digitLeds(layout), digitLeds(layout)};
    if (choice == "numpad")
        return {numpadLeds(layout), numpadLeds(layout)};
    return {digitLeds(layout), numpadLeds(layout)};  // blue left, orange right, as in the game
}

// From 10 goals on, the tens digit has its own colour.
void drawScores(std::vector<Rgb>& frame, const ScoreKeys& keys, const int scores[2],
                const Rgb colors[2], Rgb tens)
{
    QHash<int, std::vector<Rgb>> lit;
    auto add = [&](const std::vector<int>& leds, int digit, Rgb c) {
        if (digit < int(leds.size()) && leds[digit] >= 0 && leds[digit] < int(frame.size()))
            lit[leds[digit]].push_back(c);
    };
    const std::vector<int>* leds[2] = {&keys.blue, &keys.orange};
    for (const std::vector<int>* team : leds)
        for (int led : *team)
            if (led >= 0 && led < int(frame.size()))
                frame[led] = OFF;
    for (int team = 0; team < 2; team++) {
        const int score = std::clamp(scores[team], 0, 99);
        add(*leds[team], score % 10, colors[team]);
        if (score >= 10)
            add(*leds[team], score / 10, tens);
    }
    for (auto it = lit.begin(); it != lit.end(); ++it) {
        double sum[3] = {0, 0, 0};
        for (Rgb c : it.value())
            for (int i = 0; i < 3; i++)
                sum[i] += (c >> (16 - 8 * i)) & 0xFF;
        Rgb out = 0;
        for (int i = 0; i < 3; i++)
            out |= Rgb(std::lround(sum[i] / it.value().size())) << (16 - 8 * i);
        frame[it.key()] = out;
    }
}

Engine::Engine(const Layout& layout, const EngineConfig& config)
    : m_layout(layout), m_config(config)
{
    m_name = config.name.trimmed().toCaseFolded();
    m_primaryId = config.primaryId.trimmed().toCaseFolded();
    prepareKeys();
    reset();
}

void Engine::prepareKeys()
{
    m_boostLeds = boostLeds(m_layout, m_config.boostKeys);
    m_scoreKeys = scoreKeys(m_layout, m_config.scoreKeys);
}

void Engine::reset()
{
    m_team = -1;
    m_base.reset();
    m_boost = 0;
    m_scores[0] = m_scores[1] = 0;
    m_demolished = false;
    m_lastSecond.reset();
    m_crossbar.reset();
    m_overtime = false;
    m_inGoalReplay = false;
    m_ended = false;
    m_savedReplay = false;
    m_guid.clear();
}

bool Engine::isMe(const QJsonValue& value) const
{
    const QJsonObject player = value.toObject();
    const QString pid = text(player.value("PrimaryId")).toCaseFolded();
    if (!m_primaryId.isEmpty() && !pid.isEmpty())
        return pid == m_primaryId;
    return !m_name.isEmpty() && text(player.value("Name")).toCaseFolded() == m_name;
}

double Engine::timing(const QString& key) const
{
    const auto it = m_config.timing.constFind(key);
    return it != m_config.timing.constEnd() ? *it : defaultTiming(key);
}

Play Engine::flashFor(const QString& name, const QString& timingKey, Rgb color, int priority,
                      const Paint& other) const
{
    return flash(name, color, count(timingKey + "_flashes"), timing(timingKey + "_seconds"),
                 priority, other);
}

std::optional<Rgb> Engine::teamColor(int team) const
{
    if (team == 0)
        return color("blue");
    if (team == 1)
        return color("orange");
    return std::nullopt;
}

std::optional<Rgb> Engine::teamColor(const QJsonValue& team) const
{
    return teamColor(teamNumber(team));
}

std::vector<Action> Engine::handle(const QString& event, const QJsonObject& data, double now)
{
    m_now = now;
    if (event == "MatchDestroyed") {
        reset();
        return {Action::restore()};
    }
    if (event == "ReplayCreated") {
        reset();
        m_savedReplay = true;
        return {Action::restore()};
    }
    if (event == "MatchCreated")
        reset();
    if (m_savedReplay)
        return {};
    const QString guid = text(data.value("MatchGuid"));
    if (!guid.isEmpty() && !m_guid.isEmpty() && guid != m_guid)  // missed the match change
        reset();
    if (!guid.isEmpty())
        m_guid = guid;

    std::vector<Action> actions;
    if (event == "UpdateState")
        actions = onUpdateState(data);
    else if (event == "ClockUpdatedSeconds")
        actions = onClock(data);
    else if (event == "CountdownBegin")
        actions = onCountdownBegin();
    else if (event == "RoundStarted")
        actions = onRoundStarted();
    else if (event == "CrossbarHit")
        actions = onCrossbarHit(data);
    else if (event == "GoalReplayStart")
        m_inGoalReplay = true;
    else if (event == "GoalReplayEnd")
        m_inGoalReplay = false;
    else if (event == "GoalScored")
        actions = onGoalScored(data);
    else if (event == "StatfeedEvent")
        actions = onStatfeed(data);
    else if (event == "MatchEnded")
        actions = onMatchEnded(data);

    const std::optional<Paint> base = drawBase();
    if (base && base != m_base) {
        m_base = base;
        actions.insert(actions.begin(), Action::setBase(*base));
    }
    return actions;
}

std::vector<Action> Engine::disconnected()
{
    reset();
    return {Action::restore()};
}

std::vector<Action> Engine::reconfigure(const Layout& layout, const EngineConfig& config)
{
    // Compare with the settings, not with the name learned during the match.
    const bool samePlayer =
        config.primaryId.trimmed().toCaseFolded() ==
            m_config.primaryId.trimmed().toCaseFolded() &&
        config.name.trimmed().toCaseFolded() == m_config.name.trimmed().toCaseFolded();
    const QString learnedName = m_name;
    m_layout = layout;
    m_config = config;
    m_primaryId = config.primaryId.trimmed().toCaseFolded();
    m_name = samePlayer ? learnedName : config.name.trimmed().toCaseFolded();
    prepareKeys();
    if (!samePlayer)
        m_team = -1;  // found again with the next update
    const std::optional<Paint> base = drawBase();
    if (base == m_base)
        return {};
    m_base = base;
    if (!base)
        return {Action::restore()};
    return {Action::setBase(*base)};
}

// The lighting between effects: team colour, boost bar and score.
std::optional<Paint> Engine::drawBase() const
{
    const std::optional<Rgb> team = teamColor(m_team);
    if (!team)
        return std::nullopt;
    const bool showBoost = on("boost");
    const bool showScore = on("score");
    if (!(on("team_base") || showBoost || showScore))
        return std::nullopt;
    const bool dark = m_demolished || !on("team_base");
    Rgb background = dark ? OFF : *team;
    const bool fade = showBoost && m_config.boostKeys == "fade";
    if (fade) {
        // In tenths, to keep writes few: some devices pause other things to
        // take a colour (a game controller its rumble).
        const double boost = m_demolished ? 0 : std::round(m_boost / 10) / 10;
        background = mix(color("boost"), background, std::clamp(boost, 0.0, 1.0));
    }
    const bool bar = showBoost && !fade;
    if (!(bar || showScore))
        return Paint::of(background);
    std::vector<Rgb> frame(m_layout.ledCount, background);
    if (bar)
        drawBoost(frame, m_boostLeds, m_demolished ? 0 : m_boost, color("boost"));
    if (showScore) {
        const Rgb colors[2] = {color("blue"), color("orange")};
        drawScores(frame, m_scoreKeys, m_scores, colors, color("score_tens"));
    }
    return Paint::of(std::move(frame));
}

// One full flash, then three waves running outwards from the top of a column.
std::vector<Step> Engine::shockwave(Rgb color, const Paint& background, double column,
                                    bool fullFlash) const
{
    const std::vector<Rgb> behindWave = background.expand(m_layout.ledCount);
    const double scale = std::max(1.0, m_layout.width) / 21;  // made for 21 columns
    std::vector<Step> wave;
    for (double radius : {3, 7, 11, 15, 19}) {
        std::vector<Rgb> frame(m_layout.ledCount);
        for (int led = 0; led < m_layout.ledCount; led++) {
            if (!m_layout.placed(led)) {
                frame[led] = behindWave[led];
                continue;
            }
            const QPointF p = m_layout.pos[led] - QPointF(0.5, 0.5);
            const double behind = radius * scale - std::hypot(p.x() - column, p.y());
            const double glow = behind < 0 ? 0 : std::max(0.0, 1 - behind / (7 * scale));
            frame[led] = mix(color, behindWave[led], glow);  // fading tail
        }
        wave.push_back({Paint::of(std::move(frame)), timing("crossbar_wave_seconds") / 5});
    }
    std::vector<Step> steps;
    if (fullFlash)
        steps.push_back({Paint::of(color), 0.4});
    for (int i = 0, waves = count("crossbar_waves"); i < waves; i++)
        steps.insert(steps.end(), wave.begin(), wave.end());
    return steps;
}

// --- event handlers ---------------------------------------------------------

std::vector<Action> Engine::onUpdateState(const QJsonObject& data)
{
    for (const QJsonValue& value : data.value("Players").toArray()) {
        if (!isMe(value))
            continue;
        const QJsonObject player = value.toObject();
        // Goals and stats carry no ID, so learn the current name here.
        const QString name = text(player.value("Name")).toCaseFolded();
        if (!name.isEmpty())
            m_name = name;
        if (teamColor(player.value("TeamNum")))
            m_team = teamNumber(player.value("TeamNum"));
        if (live()) {
            // The game leaves out values that are zero or false.
            m_boost = number(player.value("Boost"));
            if (isTrue(player.value("bDemolished")))
                m_demolished = on("demolished");
            else if (isTrue(player.value("bHasCar")))
                m_demolished = false;
        }
        break;
    }
    const QJsonObject game = data.value("Game").toObject();
    for (const QJsonValue& value : game.value("Teams").toArray()) {
        const QJsonObject team = value.toObject();
        const int num = teamNumber(team.value("TeamNum"));
        if (num >= 0)
            m_scores[num] = int(number(team.value("Score")));
    }
    return checkOvertime(game);
}

std::vector<Action> Engine::onClock(const QJsonObject& data)
{
    std::vector<Action> actions = checkOvertime(data);
    const QJsonValue value = data.value("TimeSeconds");
    std::optional<double> second;
    if (value.isDouble())
        second = value.toDouble();
    if (second && *second >= 1 && *second <= 10 && *second == std::floor(*second) &&
        second != m_lastSecond && live() && !isTrue(data.value("bOvertime")) &&
        on("final_seconds")) {
        const Rgb c = color(*second <= 3 ? "final_three" : "final_seconds");
        actions.push_back(
            Action::effect({"final_seconds", {{Paint::of(c), timing("final_seconds_pulse")}}, 1}));
    }
    m_lastSecond = second;
    return actions;
}

std::vector<Action> Engine::checkOvertime(const QJsonObject& data)
{
    if (!isTrue(data.value("bOvertime")) || m_overtime)
        return {};
    m_overtime = true;
    if (!on("overtime"))
        return {};
    return {Action::effect(flashFor("overtime", "overtime", color("overtime"), 2))};
}

std::vector<Action> Engine::onCountdownBegin()
{
    m_inGoalReplay = m_ended = m_demolished = false;
    if (!on("countdown"))
        return {};
    // The round starts exactly 4 seconds after this event.
    const int flashes = count("countdown_flashes");
    return {Action::effect(flash("countdown", color("countdown"), flashes, 2.0 / flashes, 1))};
}

std::vector<Action> Engine::onRoundStarted()
{
    m_inGoalReplay = m_ended = false;
    if (!on("countdown"))
        return {};
    return {Action::effect({"go", {{Paint::of(color("go")), timing("go_seconds")}}, 1})};
}

std::vector<Action> Engine::onCrossbarHit(const QJsonObject& data)
{
    if (!(live() && on("crossbar")))
        return {};
    if (number(data.value("ImpactForce")) < timing("crossbar_min_force"))
        return {};
    const QJsonObject location = data.value("BallLocation").toObject();
    const double x = number(location.value("X")), y = number(location.value("Y"));
    // As seen by someone facing the goal that was hit.
    const double side = std::clamp(x / GOAL_HALF_WIDTH, -1.0, 1.0) * (y > 0 ? -1 : 1);
    const double column = (std::max(1.0, m_layout.width) - 1) / 2 * (1 + side);
    m_crossbar = std::make_pair(m_now, column);
    const Paint background = drawBase().value_or(Paint::of(OFF));
    return {Action::effect({"crossbar", shockwave(color("crossbar"), background, column), 2,
                            false})};
}

std::vector<Action> Engine::onGoalScored(const QJsonObject& data)
{
    if (!(live() && on("goal")))
        return {};
    const QJsonValue scorer = data.value("Scorer");
    const int scorerTeam = teamNumber(scorer.toObject().value("TeamNum"));
    const std::optional<Rgb> teamCol = teamColor(scorerTeam);
    if (!teamCol)
        return {};
    const auto hit = m_crossbar;
    m_crossbar.reset();
    if (hit && m_now - hit->first <= CROSSBAR_GOAL_SECONDS && m_team >= 0 &&
        scorerTeam == m_team && on("crossbar")) {
        // Off the bar and in: the crossbar waves go on, in green.
        const Paint background = drawBase().value_or(Paint::of(OFF));
        return {Action::effect({"crossbar_goal",
                                shockwave(color("crossbar_goal"), background, hit->second, false),
                                3})};
    }
    if (isMe(scorer))
        return {Action::effect(
            flashFor("my_goal", "my_goal", color("own_goal_scored"), 3, Paint::of(*teamCol)))};
    // Black in between, so it also shows when it matches the base colour.
    return {Action::effect(flashFor("goal", "goal", *teamCol, 3, Paint::of(OFF)))};
}

std::vector<Action> Engine::onStatfeed(const QJsonObject& data)
{
    if (!live())
        return {};
    static const QHash<QString, QString> effects = {
        {"save", "save"}, {"epicsave", "save"}, {"assist", "assist"},
        {"demolish", "demo"}, {"demolition", "demo"}};
    const QString stat = text(data.value("EventName")).remove(' ').toCaseFolded();
    const QString effect = effects.value(stat);
    if (effect.isEmpty())
        return {};
    const bool byMe = isMe(data.value("MainTarget"));
    if (effect == "demo") {
        const QJsonValue victim = data.value("SecondaryTarget");
        const QString name = byMe ? "demo" : isMe(victim) ? "demolished" : QString();
        std::optional<Rgb> c = teamColor(victim.toObject().value("TeamNum"));
        if (name.isEmpty() || !c || !on(name))
            return {};
        if (name == "demolished")
            m_demolished = true;  // dark until the car is back
        if (!m_config.teamColored.value(name, true))
            c = color(name);
        // By default in the colour of whoever was demolished; black in between,
        // so it also shows when that is the base colour.
        return {Action::effect(flashFor(name, name, *c, 2, Paint::of(OFF)))};
    }
    if (byMe && on(effect))
        return {Action::effect(flashFor(effect, effect, color(effect), 2))};
    return {};
}

std::vector<Action> Engine::onMatchEnded(const QJsonObject& data)
{
    m_ended = true;
    const int winner = teamNumber(data.value("WinnerTeamNum"));
    if (m_team < 0 || winner < 0 || !on("match_end"))
        return {};
    if (winner == m_team)
        return {Action::effect(flashFor("win", "win", color("win"), 4))};
    return {Action::effect({"loss", {{Paint::of(color("loss")), timing("loss_seconds")}}, 4})};
}

}  // namespace rl
