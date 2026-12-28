#include "Player.h"

#include <QDebug>
#include <cmath>

namespace rl {

Player::Player(Sink sink, double maxWritesPerSecond, QObject* parent)
    : QObject(parent), m_sink(std::move(sink))
{
    setMaxWritesPerSecond(maxWritesPerSecond);
    m_clock.start();
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (m_phase == RateWait)
            doWrite();
        else
            tick();
    });
    m_followUp.setSingleShot(true);
    connect(&m_followUp, &QTimer::timeout, this, &Player::refresh);
    connect(&m_repeat, &QTimer::timeout, this, &Player::refresh);
}

void Player::setRepeatSeconds(double seconds)
{
    const int ms = seconds > 0 ? int(std::lround(std::max(0.5, seconds) * 1000)) : 0;
    if (ms == 0) {
        m_repeat.stop();
        m_repeat.setInterval(0);
        return;
    }
    if (m_repeat.interval() == ms && (m_repeat.isActive() || !(m_shownKnown && m_shown)))
        return;
    m_repeat.setInterval(ms);
    if (m_shownKnown && m_shown)
        m_repeat.start();
}

// Sends the picture again. During an effect there is nothing to do: its
// steps are being written anyway.
void Player::refresh()
{
    if (m_phase != Idle || !m_shownKnown || !m_shown || !m_target)
        return;
    m_shownKnown = false;
    m_stepStart = now();
    m_hold = -1;
    attemptWrite();
}

void Player::setMaxWritesPerSecond(double rate)
{
    m_minInterval = 1 / std::max(0.5, rate);
}

void Player::apply(const Action& action)
{
    switch (action.kind) {
    case Action::PlayEffect:
        if (m_effect && m_effect->priority > action.play.priority)
            return;
        if (m_effect && m_effect->name == action.play.name && !action.play.restart)
            return;
        m_effect = action.play;
        m_steps.assign(action.play.steps.begin(), action.play.steps.end());
        emit effectStarted(action.play.name);
        break;
    case Action::SetBase:
        m_base = action.base;
        if (m_effect)  // picked up when the effect is over
            return;
        break;
    case Action::Restore:
        m_base.reset();
        m_effect.reset();
        m_steps.clear();
        break;
    }
    wake();
}

void Player::resync()
{
    m_shownKnown = false;
    wake();
}

void Player::wake()
{
    if (m_phase == RateWait) {  // the write goes first, then the news
        m_pendingWake = true;
        return;
    }
    m_phase = Holding;
    m_timer.start(0);
}

void Player::tick()
{
    m_pendingWake = false;
    m_stepStart = now();
    if (!m_steps.empty()) {
        const Step step = m_steps.front();
        m_steps.pop_front();
        m_target = step.color.isBase() ? m_base : std::optional<Paint>(step.color);
        m_hold = step.seconds;
    } else {
        m_effect.reset();
        m_target = m_base;
        m_hold = -1;
    }
    attemptWrite();
}

bool Player::sameAsShown(const std::optional<Paint>& target) const
{
    return m_shownKnown && target == m_shown;
}

void Player::attemptWrite()
{
    if (sameAsShown(m_target)) {
        afterWrite(true);
        return;
    }
    const double wait = m_lastWrite + m_minInterval - now();
    if (wait > 0) {
        m_phase = RateWait;
        m_timer.start(int(std::ceil(wait * 1000)));
        return;
    }
    doWrite();
}

void Player::doWrite()
{
    m_phase = Idle;
    m_lastWrite = now();
    const bool takingOver = m_target && !(m_shownKnown && m_shown);
    const bool ok = m_sink(m_target ? &*m_target : nullptr);
    if (ok && takingOver && !m_shown) {  // was the user's own lighting
        m_followUp.start(int(FOLLOW_UP_SECONDS * 1000));
        if (m_repeat.interval() > 0)
            m_repeat.start();
    } else if (ok && !m_target) {
        m_followUp.stop();
        m_repeat.stop();
    }
    if (ok) {
        m_shown = m_target;
        m_shownKnown = true;
        m_writes++;
        if (!m_target)
            m_writes = 0;
    }
    afterWrite(ok);
}

void Player::afterWrite(bool ok)
{
    if (m_pendingWake) {
        m_phase = Holding;
        m_timer.start(0);
        return;
    }
    double hold = m_hold;
    if (!ok && hold < 0)
        hold = RETRY_SECONDS;
    else if (hold >= 0)  // keep the beat: writing takes time too
        hold = std::max(0.0, hold - (now() - m_stepStart));
    if (hold < 0) {
        m_phase = Idle;
        m_timer.stop();
        return;
    }
    m_phase = Holding;
    m_timer.start(int(std::lround(hold * 1000)));
}

void Player::shutdown()
{
    m_timer.stop();
    m_followUp.stop();
    m_repeat.stop();
    m_phase = Idle;
    m_pendingWake = false;
    m_base.reset();
    m_effect.reset();
    m_steps.clear();
    m_target.reset();
    if (m_shownKnown && !m_shown)
        return;
    if (m_sink(nullptr)) {
        m_shown.reset();
        m_shownKnown = true;
    }
}

}  // namespace rl
