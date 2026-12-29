// The whole plugin without its window: on/off, previews, player choice, setup.
#include "App.h"
#include "helpers.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace rl;
using namespace t;

namespace {

constexpr qint64 RESTORE = -1;
const QString MY_ID = "Steam|76561190000000001|0";

struct FakeDevice : Device {
    std::vector<qint64> log;  // one LED's colour per write, or RESTORE
    bool taken = false;
    int led = 12;  // F1 on the reference keyboard
    int count = 126;
    bool show(const Paint& p) override
    {
        taken = true;
        log.push_back(qint64(p.expand(count)[led]));
        return true;
    }
    bool restore() override
    {
        if (taken)
            log.push_back(RESTORE);
        taken = false;
        return true;
    }
    int restores() const { return int(std::count(log.begin(), log.end(), RESTORE)); }
};

QJsonObject myState(int team = 1, double boost = 0)
{
    QJsonObject me = with(ME, {{"PrimaryId", MY_ID}, {"TeamNum", team}, {"bHasCar", true}});
    if (boost > 0)
        me["Boost"] = boost;
    return {{"MatchGuid", "A"},
            {"Players", QJsonArray{with(FOE, {{"PrimaryId", "Epic|2|0"}}), me}},
            {"Game", QJsonObject{}}};
}

// A device with one light, like a game controller's light bar.
DeviceInfo oneLight(const QString& name, DeviceKind kind, const QString& location)
{
    DeviceInfo info;
    info.name = name;
    info.location = location;
    info.kind = kind;
    info.ledNames = QStringList{QString("Light")};
    ZoneInfo zone;
    zone.name = "Light";
    zone.count = 1;
    info.zones.push_back(zone);
    return info;
}

struct FakePad : FakeDevice {
    FakePad()
    {
        led = 0;
        count = 1;
    }
};

struct Fixture {
    QTemporaryDir dir;
    QString path;
    FakeDevice device;  // before app: the app restores it when it goes
    std::unique_ptr<App> app;
    explicit Fixture(const std::function<void(Settings&)>& change = {})
    {
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        path = dir.path() + "/plugins/settings/RocketLeagueRGB.json";
        Settings s = Settings::defaults();
        s.primaryId = MY_ID;
        s.enabled["boost"] = false;
        s.enabled["score"] = false;
        if (change)
            change(s);
        s.save(path);
        app = std::make_unique<App>(path);
        app->setDevices({{&device, referenceKeyboard()}});
    }
};

}  // namespace

class TestApp : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void showsTheMatchAndRestoresAfterIt()
    {
        Fixture f;
        f.app->feed("UpdateState", myState());
        QTRY_COMPARE(f.device.log, (std::vector<qint64>{C("orange")}));
        QVERIFY(f.app->playerFound());
        QVERIFY(f.app->displayed() == Paint::of(C("orange")));
        f.app->feed("MatchDestroyed", {});
        QTRY_COMPARE(f.device.log, (std::vector<qint64>{C("orange"), RESTORE}));
        QVERIFY(!f.app->displayed());
    }

    void onOffSwitch()
    {
        Fixture f([](Settings& s) { s.effectsOn = false; });
        f.app->feed("UpdateState", myState());
        QTest::qWait(50);
        QVERIFY(f.device.log.empty());
        QVERIFY(!f.app->displayed());
        f.app->setEffectsOn(true);
        QTRY_COMPARE(f.device.log, (std::vector<qint64>{C("orange")}));
        f.app->setEffectsOn(false);
        QCOMPARE(f.device.log, (std::vector<qint64>{C("orange"), RESTORE}));
        QVERIFY(!Settings::load(f.path).effectsOn);  // kept for the next start
    }

    void previewThenOwnLighting()
    {
        Fixture f;
        QStringList displays;
        f.app->preview("save");
        QCOMPARE(f.app->previewing(), QString("save"));
        QTRY_VERIFY(std::count(f.device.log.begin(), f.device.log.end(), qint64(C("save"))) >= 2);
        QTRY_VERIFY_WITH_TIMEOUT(f.app->previewing().isEmpty(), 4000);
        QCOMPARE(f.device.log.back(), RESTORE);
        QVERIFY(!f.app->displayed());
    }

    void previewHandsBackToTheMatch()
    {
        Fixture f;
        f.app->feed("UpdateState", myState(0));
        QTRY_COMPARE(f.device.log, (std::vector<qint64>{C("blue")}));
        f.app->preview("assist");
        QTRY_VERIFY(std::count(f.device.log.begin(), f.device.log.end(), qint64(C("assist"))));
        f.app->stopPreview();
        QTRY_COMPARE(f.device.log.back(), qint64(C("blue")));
        QVERIFY(f.app->displayed() == Paint::of(C("blue")));
        QCOMPARE(f.device.restores(), 0);
    }

    void previewOnlyOnScreen()
    {
        Fixture f([](Settings& s) { s.previewOnDevices = false; });
        f.app->feed("UpdateState", myState(0));
        QTRY_COMPARE(f.device.log, (std::vector<qint64>{C("blue")}));
        bool sawSave = false;
        connect(f.app.get(), &App::displayChanged, [&] {
            sawSave = sawSave || f.app->displayed() == Paint::of(C("save"));
        });
        f.app->preview("save");
        QTRY_VERIFY(sawSave);
        QCOMPARE(f.device.log, (std::vector<qint64>{C("blue")}));
        f.app->stopPreview();
    }

    void boostPreviewFollowsTheChosenRow()
    {
        Fixture f([](Settings& s) {
            s.devices[deviceId(referenceKeyboard())].boostKeys = "digits";
        });
        std::vector<Rgb> last;
        connect(f.app.get(), &App::displayChanged, [&] {
            if (f.app->displayed())
                last = f.app->displayed()->expand(126);
        });
        f.app->preview("boost");
        QTRY_VERIFY_WITH_TIMEOUT(!last.empty() && last[61] == C("boost"), 3000);  // the 0 key
        QVERIFY(last[12] != C("boost"));  // F1 is not the bar now
        f.app->stopPreview();
    }

    void choosingAPlayer()
    {
        Fixture f([](Settings& s) { s.primaryId.clear(); });
        QList<SeenPlayer> seen;
        connect(f.app.get(), &App::playersChanged, [&] {
            if (seen.isEmpty())
                seen = f.app->players();
        });
        for (const auto& [event, data] : recording())
            f.app->feed(event, data);
        QVERIFY(!f.app->playerFound());
        QCOMPARE(seen.size(), 1);  // the bot is left out
        QCOMPARE(seen[0].primaryId, MY_ID);
        f.app->choosePlayer(seen[0]);
        f.app->feed("UpdateState", myState());
        QVERIFY(f.app->playerFound());
        QCOMPARE(Settings::load(f.path).primaryId, MY_ID);
    }

    void choosesThePlayerTheCameraFollows()
    {
        Fixture f([](Settings& s) { s.primaryId.clear(); });
        QJsonObject state = myState();
        QJsonObject game{{"bHasTarget", true}, {"bReplay", true}, {"Target", ME}};
        state["Game"] = game;
        f.app->feed("UpdateState", state);
        QVERIFY(f.app->settings().primaryId.isEmpty());  // not during a replay
        game.remove("bReplay");
        state["Game"] = game;
        f.app->feed("UpdateState", state);
        QCOMPARE(f.app->settings().primaryId, MY_ID);
        QCOMPARE(f.app->settings().playerName, QString("Me"));
        QVERIFY(f.app->playerFound());
        QCOMPARE(f.app->team(), 1);
        QCOMPARE(Settings::load(f.path).primaryId, MY_ID);

        // A chosen player stays, whoever the camera follows.
        game["Target"] = FOE;
        state["Game"] = game;
        f.app->feed("UpdateState", state);
        QCOMPARE(f.app->settings().primaryId, MY_ID);
    }

    void neverChoosesABot()
    {
        Fixture f([](Settings& s) { s.primaryId.clear(); });
        QJsonObject state = myState();
        QJsonArray players = state["Players"].toArray();
        players[0] = with(FOE, {{"PrimaryId", "Unknown|0|0"}});
        state["Players"] = players;
        state["Game"] = QJsonObject{{"bHasTarget", true}, {"Target", FOE}};
        f.app->feed("UpdateState", state);
        QVERIFY(f.app->settings().primaryId.isEmpty());
    }

    void setUpAndUndo()
    {
        // A game file of the test's own: the real game is never touched.
        QTemporaryDir home;
        const QString user = home.path() + "/TAStatsAPI.ini";
        {
            QFile ini(user);
            QVERIFY(ini.open(QIODevice::WriteOnly));
            ini.write("[x]\nPacketSendRate=0\n");
        }
        Fixture f([](Settings& s) { s.colors["blue"] = 0x111111; });
        bool running = true;
        f.app->setGameChecks([&] { return user; }, [&] { return running; });
        QVERIFY(f.app->statsApiOff());
        QVERIFY(!f.app->setUp().ok);  // not while the game runs
        QVERIFY(!QFile::exists(user + ".bak"));
        running = false;
        const game::Result r = f.app->setUp();
        QVERIFY2(r.ok, qPrintable(r.message));
        QVERIFY(!f.app->statsApiOff());
        QCOMPARE(f.app->settings().gameFile, user);
        QVERIFY(QFile::exists(user + ".bak"));

        const game::Result u = f.app->undo();
        QVERIFY2(u.ok, qPrintable(u.message));
        QVERIFY(!QFile::exists(user + ".bak"));
        QCOMPARE(f.app->settings().colors.value("blue"), C("blue"));
        QVERIFY(f.app->settings().primaryId.isEmpty());
        QVERIFY(!QFile::exists(f.path));
    }

    void setUpWithoutTheGame()
    {
        Fixture f;
        f.app->setGameChecks([] { return QString(); }, [] { return false; });
        QVERIFY(!f.app->setUp().ok);
        QVERIFY(f.app->undo().ok);  // nothing to put back, settings still reset
    }

    void drawsOnKeyboardsAndControllersButNotOnOtherDevices()
    {
        FakePad pad, board;
        Fixture f;
        f.app->setDevices({{&f.device, referenceKeyboard()},
                           {&pad, oneLight("Pad", DeviceKind::Gamepad, "HID: 2")},
                           {&board, oneLight("Mainboard", DeviceKind::Other, "I2C: 1")}});
        QCOMPARE(f.app->inUse().size(), 2);
        f.app->feed("UpdateState", myState());
        QTRY_COMPARE(pad.log, (std::vector<qint64>{C("orange")}));
        QTRY_COMPARE(f.device.log, (std::vector<qint64>{C("orange")}));
        QVERIFY(board.log.empty());
        f.app->feed("MatchDestroyed", {});
        QTRY_COMPARE(pad.restores(), 1);
        QTRY_COMPARE(f.device.restores(), 1);
    }

    void aModelListedTwiceIsUsedOnce()
    {
        FakeDevice twin;
        Fixture f;
        DeviceInfo second = referenceKeyboard();
        second.location = "HID: 9";
        f.app->setDevices({{&f.device, referenceKeyboard()}, {&twin, second}});
        QCOMPARE(f.app->inUse(), QStringList{deviceId(referenceKeyboard())});
        QVERIFY(!f.app->deviceSettings(deviceId(second)).on);
    }

    void aDeviceSwitchedOnDuringAMatchShowsItAtOnce()
    {
        FakePad board;
        Fixture f;
        const DeviceInfo info = oneLight("Mainboard", DeviceKind::Other, "I2C: 1");
        f.app->setDevices({{&f.device, referenceKeyboard()}, {&board, info}});
        f.app->feed("UpdateState", myState());
        QTRY_COMPARE(f.device.log.size(), size_t(1));
        f.app->changeDevice(deviceId(info), [](DeviceSettings& s) { s.on = true; });
        QTRY_COMPARE(board.log, (std::vector<qint64>{C("orange")}));
        f.app->changeDevice(deviceId(info), [](DeviceSettings& s) { s.on = false; });
        QCOMPARE(board.restores(), 1);
        QCOMPARE(f.device.restores(), 0);  // the others go on
    }

    void effectsCanBeOffOnOneDevice()
    {
        FakePad pad;
        Fixture f;
        const DeviceInfo info = oneLight("Pad", DeviceKind::Gamepad, "HID: 2");
        f.app->setDevices({{&f.device, referenceKeyboard()}, {&pad, info}});
        f.app->changeDevice(deviceId(info), [](DeviceSettings& d) { d.enabled["team_base"] = false; });
        QVERIFY(!f.app->effectSettings(deviceId(info)).enabled.value("team_base"));
        QVERIFY(f.app->effectSettings(deviceId(referenceKeyboard())).enabled.value("team_base"));
        f.app->feed("UpdateState", myState());
        QTRY_COMPARE(f.device.log, (std::vector<qint64>{C("orange")}));
        QVERIFY(std::find(pad.log.begin(), pad.log.end(), qint64(C("orange"))) == pad.log.end());
    }

    void thePictureIsSentOnceMoreAfterTakingOver()
    {
        Fixture f;
        f.app->feed("UpdateState", myState());
        QTRY_COMPARE(f.device.log, (std::vector<qint64>{C("orange")}));
        QTest::qWait(int(Player::FOLLOW_UP_SECONDS * 1000) + 300);
        QCOMPARE(f.device.log, (std::vector<qint64>{C("orange"), C("orange")}));
        QTest::qWait(1500);  // keyboards: only once
        QCOMPARE(f.device.log.size(), size_t(2));
    }

    void gameControllersArePaintedAgainNowAndThen()
    {
        FakePad pad;
        Fixture f;
        const DeviceInfo info = oneLight("Pad", DeviceKind::Gamepad, "HID: 2");
        f.app->setDevices({{&pad, info}});
        QCOMPARE(f.app->deviceSettings(deviceId(info)).repeatSeconds, App::GAMEPAD_REPEAT_SECONDS);
        f.app->changeDevice(deviceId(info), [](DeviceSettings& d) { d.repeatSeconds = 0.5; });
        f.app->feed("UpdateState", myState());
        QTRY_VERIFY(pad.log.size() >= 4);
        for (qint64 c : pad.log)
            QCOMPARE(c, qint64(C("orange")));
        f.app->feed("MatchDestroyed", {});
        QTRY_COMPARE(pad.restores(), 1);
        const size_t after = pad.log.size();
        QTest::qWait(1200);  // nothing more once the match is over
        QCOMPARE(pad.log.size(), after);
    }

    void boostFadesOnADeviceWithoutKeys()
    {
        FakePad pad;
        Fixture f([](Settings& s) { s.enabled["boost"] = true; });
        const DeviceInfo info = oneLight("Pad", DeviceKind::Gamepad, "HID: 2");
        f.app->setDevices({{&pad, info}});
        QCOMPARE(f.app->deviceSettings(deviceId(info)).boostKeys, QString("fade"));
        f.app->feed("UpdateState", myState(1, 47));  // shown as half
        QTRY_COMPARE(pad.log, (std::vector<qint64>{mix(C("boost"), C("orange"), 0.5)}));
    }

    void previewWithoutKeyboard()
    {
        Fixture f;
        f.app->setDevices({});
        QCOMPARE(f.app->layout().ledCount, 126);  // drawn on a stand-in keyboard
        bool shown = false;
        connect(f.app.get(), &App::displayChanged, [&] { shown = shown || f.app->displayed(); });
        f.app->preview("goal");
        QTRY_VERIFY(shown);
        f.app->stopPreview();
        QVERIFY(f.device.log.empty());
    }
};

QTEST_GUILESS_MAIN(TestApp)
#include "test_app.moc"
