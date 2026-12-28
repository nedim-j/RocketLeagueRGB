// Plays lighting actions one at a time, with as few keyboard writes as possible.
//
// A port of src/rocketleague_rgb/player.py, on Qt timers instead of asyncio.
#pragma once

#include "Engine.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <deque>
#include <functional>
#include <optional>

namespace rl {

class Player : public QObject {
    Q_OBJECT
public:
    // Shows a picture; nullptr means "back to the user's own lighting".
    // Returns false if the keyboard could not be reached.
    using Sink = std::function<bool(const Paint*)>;

    static constexpr double RETRY_SECONDS = 5.0;

    explicit Player(Sink sink, double maxWritesPerSecond = 10, QObject* parent = nullptr);

    void apply(const Action& action);
    void setMaxWritesPerSecond(double rate);
    // Forget what the keyboard shows and write the current picture again.
    void resync();
    // Back to the user's own lighting right now, if anything else is shown.
    void shutdown();

    const std::optional<Paint>& base() const { return m_base; }
    QString effectName() const { return m_effect ? m_effect->name : QString(); }
    int writes() const { return m_writes; }

signals:
    void effectStarted(const QString& name);

private:
    enum Phase { Idle, Holding, RateWait };

    void wake();
    void tick();
    void attemptWrite();
    void doWrite();
    void afterWrite(bool ok);
    double now() const { return m_clock.nsecsElapsed() / 1e9; }
    bool sameAsShown(const std::optional<Paint>& target) const;

    Sink m_sink;
    double m_minInterval;
    QTimer m_timer;
    QElapsedTimer m_clock;
    Phase m_phase = Idle;
    bool m_pendingWake = false;

    std::optional<Paint> m_base;  // nullopt: the user's own lighting
    std::optional<Play> m_effect;
    std::deque<Step> m_steps;

    std::optional<Paint> m_target;
    double m_hold = -1;  // < 0: until woken
    double m_stepStart = 0;

    bool m_shownKnown = true;
    std::optional<Paint> m_shown;  // nullopt: the user's own lighting
    double m_lastWrite = -1e9;
    int m_writes = 0;
};

}  // namespace rl
