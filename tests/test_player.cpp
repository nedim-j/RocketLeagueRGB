// The player, ported from tests/test_core.py. Colours stand for pictures here.
#include "Player.h"

#include <QtTest>
#include <functional>

using namespace rl;

namespace {

constexpr qint64 RESTORE = -1;

struct FakeKeyboard {
    std::vector<qint64> log;
    bool fail = false;
    bool write(const Paint* p)
    {
        if (fail)
            return false;
        log.push_back(p ? qint64(p->solid) : RESTORE);
        return true;
    }
};

std::vector<qint64> play(const std::function<void(Player&, FakeKeyboard&)>& script,
                         double rate = 1000)
{
    FakeKeyboard kb;
    Player p([&kb](const Paint* paint) { return kb.write(paint); }, rate);
    script(p, kb);
    p.shutdown();
    return kb.log;
}

Action step(const char* name, Rgb color, double seconds, int priority, bool restart = true)
{
    return Action::effect({name, {{Paint::of(color), seconds}}, priority, restart});
}

}  // namespace

class TestPlayer : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void effectThenBaseThenRestore()
    {
        const auto log = play([](Player& p, FakeKeyboard&) {
            p.apply(Action::setBase(Paint::of(0xB)));
            QTest::qWait(30);
            p.apply(Action::effect(flash("x", 0xF, 2, 0.02, 1)));
            QTest::qWait(200);
        });
        QCOMPARE(log, (std::vector<qint64>{0xB, 0xF, 0xB, 0xF, 0xB, RESTORE}));
    }

    void noWriteWithoutAMatch()
    {
        const auto log = play([](Player&, FakeKeyboard&) { QTest::qWait(30); });
        QVERIFY(log.empty());
    }

    void priority()
    {
        const auto log = play([](Player& p, FakeKeyboard&) {
            p.apply(step("big", 0xA, 0.05, 3));
            QTest::qWait(20);
            p.apply(step("small", 0x5, 0.05, 1));
            QTest::qWait(100);
            p.apply(step("small", 0x5, 5, 1));
            QTest::qWait(20);
            p.apply(step("next", 0xE, 0.02, 1));
            QTest::qWait(50);
        });
        QCOMPARE(log, (std::vector<qint64>{0xA, RESTORE, 0x5, 0xE, RESTORE}));
    }

    void noRestartWhileRunning()
    {
        const auto log = play([](Player& p, FakeKeyboard&) {
            const Action wave =
                Action::effect({"w", {{Paint::of(1), 0.03}, {Paint::of(2), 0.03}}, 1, false});
            p.apply(wave);
            QTest::qWait(45);
            p.apply(wave);
            QTest::qWait(100);
        });
        QCOMPARE(log, (std::vector<qint64>{1, 2, RESTORE}));
    }

    void rateLimit()
    {
        play(
            [](Player& p, FakeKeyboard& kb) {
                p.apply(Action::effect(flash("x", 0xF, 50, 0.001, 1, Paint::of(0))));
                QTest::qWait(500);
                QVERIFY2(kb.log.size() <= 11, qPrintable(QString::number(kb.log.size())));
                QVERIFY(kb.log.size() >= 5);
            },
            20);
    }

    void survivesAnOutage()
    {
        const auto log = play([](Player& p, FakeKeyboard& kb) {
            kb.fail = true;
            p.apply(Action::setBase(Paint::of(0xB)));
            QTest::qWait(30);
            kb.fail = false;
            p.apply(Action::setBase(Paint::of(0xC)));
            QTest::qWait(30);
        });
        QCOMPARE(log, (std::vector<qint64>{0xC, RESTORE}));
    }

    void resyncWritesAgain()
    {
        const auto log = play([](Player& p, FakeKeyboard&) {
            p.apply(Action::setBase(Paint::of(0xB)));
            QTest::qWait(30);
            p.resync();
            QTest::qWait(30);
        });
        QCOMPARE(log, (std::vector<qint64>{0xB, 0xB, RESTORE}));
    }
};

QTEST_GUILESS_MAIN(TestPlayer)
#include "test_player.moc"
