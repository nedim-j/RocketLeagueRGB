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
    const bool ok = m_sink(m_target ? &*m_target : nullptr);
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
