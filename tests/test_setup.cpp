// Game setup and settings, ported from tests/test_app.py.
#include "GameSetup.h"
#include "Settings.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

using namespace rl;

namespace {

const QByteArray INI =
    "[TAGame.MatchStatsExporter_TA]\r\nPort=49123\r\nWebPort=49124\r\nPacketSendRate=0\r\n";

void write(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

QByteArray read(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString makeSteam(const QString& home, bool prefix = true)
{
    const QString root = home + "/.local/share/Steam";
    const QString other = home + "/games";
    write(root + "/steamapps/libraryfolders.vdf",
          QString("\"libraryfolders\"\n{\n \"0\" { \"path\" \"%1\" }\n \"1\" { \"path\" \"%2\" }\n}\n")
              .arg(root, other)
              .toUtf8());
    const QString install = other + "/" + game::INSTALL_FILE;
    write(install, INI);
    if (!prefix)
        return install;
    const QString user = other + "/" + game::PREFIX_FILE;
    write(user, INI);
    return user;
}

}  // namespace

namespace {

DeviceSettings device(bool on, const QString& boostKeys, const QString& scoreKeys)
{
    DeviceSettings d;
    d.on = on;
    d.boostKeys = boostKeys;
    d.scoreKeys = scoreKeys;
    return d;
}

}  // namespace

class TestSetup : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void findsTheFileTheGameReads()
    {
        for (bool prefix : {true, false}) {
            QTemporaryDir home;
            const QString expected = makeSteam(home.path(), prefix);
            QCOMPARE(game::findSettings({home.path() + "/.local/share/Steam"}), expected);
            QCOMPARE(game::findSettings({home.path() + "/nobody"}), QString());
        }
    }

    void findsTheUsersCopyInDocuments()
    {
        QTemporaryDir home;
        makeSteam(home.path());
        const QString documents = home.path() + "/Documents";
        const QString user = documents + "/" + game::USER_FILE;
        write(user, INI);
        QCOMPARE(game::findSettings({home.path() + "/.local/share/Steam"}, documents), user);
    }

    void findsOtherInstalls()
    {
        QTemporaryDir home;
        const QString install = home.path() + "/Epic Games/rocketleague";
        write(install + "/TAGame/Config/DefaultStatsAPI.ini", INI);
        QCOMPARE(game::findSettings({}, home.path() + "/Documents", {install}),
                 install + "/TAGame/Config/DefaultStatsAPI.ini");
    }

    void readsWindowsLibraryPaths()
    {
        // Steam on Windows writes "C:\\Games\\Steam" with doubled backslashes.
        QTemporaryDir home;
        const QString root = home.path() + "/Steam";
        const QString other = home.path() + "/Games/Steam";
        QDir().mkpath(other);
        QString escaped = QDir::toNativeSeparators(other);
        escaped.replace("\\", "\\\\");
        write(root + "/steamapps/libraryfolders.vdf",
              QString("\"libraryfolders\"\n{\n \"0\" { \"path\" \"%1\" }\n}\n").arg(escaped).toUtf8());
        const QStringList libraries = game::steamLibraries({root});
        QCOMPARE(libraries.size(), 2);
        QCOMPARE(QFileInfo(libraries[0]).canonicalFilePath(), QFileInfo(other).canonicalFilePath());
    }

    void enableKeepsBackupAndLineEndings()
    {
        QTemporaryDir home;
        const QString path = makeSteam(home.path());
        const game::Result r = game::enable(path, 2);
        QVERIFY(r.ok);
        QVERIFY(r.message.contains("now on"));
        QCOMPARE(read(path), QByteArray(INI).replace("Rate=0", "Rate=2"));
        QVERIFY(game::isOn(path));
        QVERIFY(!game::isOn(path + ".bak"));
        QCOMPARE(read(path + ".bak"), INI);
        const game::Result again = game::enable(path, 5);
        QVERIFY(again.ok && again.message.contains("already on"));
        write(path, "[x]\n");
        QVERIFY(!game::enable(path).ok);
        QVERIFY(!game::enable(home.path() + "/missing.ini").ok);
        QVERIFY(!game::isOn(home.path() + "/missing.ini"));
    }

    void undoPutsTheFileBack()
    {
        QTemporaryDir home;
        const QString path = makeSteam(home.path());
        QVERIFY(game::enable(path, 2).ok);
        const game::Result r = game::restore(path);
        QVERIFY(r.ok);
        QCOMPARE(read(path), INI);
        QVERIFY(!QFile::exists(path + ".bak"));
        const game::Result nothing = game::restore(path);
        QVERIFY(nothing.ok && nothing.message.contains("nothing to undo"));
        QCOMPARE(read(path), INI);
    }

    void findsRunningPrograms()
    {
        // This test's own program is running, on any system.
        const QString self = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
        QVERIFY(game::running("/proc", self));
        QVERIFY(!game::running("/proc", QUuid::createUuid().toString(QUuid::WithoutBraces) + ".exe"));
    }

#ifdef Q_OS_LINUX
    void findsTheRunningGame()
    {
        QTemporaryDir proc;
        write(proc.path() + "/1/cmdline", QByteArray("bash\0", 5));
        QVERIFY(!game::running(proc.path()));
        write(proc.path() + "/4242/cmdline", QByteArray("Z:\\RocketLeague.exe\0-x\0", 23));
        QVERIFY(game::running(proc.path()));
    }
#endif

    void settingsDefaultsAndRoundTrip()
    {
        QTemporaryDir dir;
        const QString path = dir.path() + "/plugins/settings/RocketLeagueRGB.json";
        Settings s = Settings::load(path);
        QCOMPARE(s.colors.value("blue"), Rgb(0x0040FF));
        QVERIFY(s.enabled.value("boost"));
        QVERIFY(s.effectsOn);
        s.colors["blue"] = 0x00FF00;
        s.enabled["boost"] = false;
        s.primaryId = "Steam|1|0";
        DeviceSettings pad = device(false, "fade", "split");
        pad.enabled["goal"] = false;
        pad.colors["blue"] = 0x123456;
        pad.teamColored["demo"] = false;
        pad.timing["goal_flashes"] = 2;
        pad.repeatSeconds = 2.5;
        s.devices["Pad @ HID: 2"] = pad;
        s.devices["Board @ HID: 1"] = device(true, "row:3", "digits");
        s.effectsOn = false;
        s.afterGame = "Evening";
        s.teamColored["demo"] = false;
        s.timing["goal_flashes"] = 7;
        QVERIFY(s.save(path));
        const Settings back = Settings::load(path);
        QCOMPARE(back.colors.value("blue"), Rgb(0x00FF00));
        QCOMPARE(back.colors.value("orange"), Rgb(0xFF5000));
        QVERIFY(!back.enabled.value("boost"));
        QCOMPARE(back.primaryId, QString("Steam|1|0"));
        QVERIFY(!back.effectsOn);
        QCOMPARE(back.devices.size(), 2);
        QVERIFY((back.devices.value("Board @ HID: 1") == device(true, "row:3", "digits")));
        QVERIFY((back.devices.value("Pad @ HID: 2") == pad));
        QCOMPARE(back.afterGame, QString("Evening"));
        QVERIFY(!back.teamColored.value("demo"));
        QVERIFY(back.teamColored.value("demolished"));
        QCOMPARE(back.timing.value("goal_flashes"), 7.0);
        QCOMPARE(back.timing.value("goal_seconds"), 0.35);
    }

    void aDevicesOwnSettingsComeFirst()
    {
        Settings s = Settings::defaults();
        DeviceSettings pad;
        pad.enabled["goal"] = false;
        pad.colors["blue"] = 0x123456;
        pad.timing["goal_flashes"] = 2;
        const EngineConfig c = s.engineConfig(pad);
        QVERIFY(!c.enabled.value("goal"));
        QCOMPARE(c.colors.value("blue"), Rgb(0x123456));
        QCOMPARE(c.timing.value("goal_flashes"), 2.0);
        QVERIFY(s.engineConfig().enabled.value("goal"));  // the shared ones stay
        s.enabled["save"] = false;  // what the device doesn't set comes from them
        s.colors["orange"] = 0x654321;
        QVERIFY(!s.engineConfig(pad).enabled.value("save"));
        QCOMPARE(s.engineConfig(pad).colors.value("orange"), Rgb(0x654321));
    }

    void timingsOutOfRangeAreClamped()
    {
        QTemporaryDir dir;
        const QString path = dir.path() + "/s.json";
        write(path, "{\"timing\": {\"goal_flashes\": 500, \"go_seconds\": \"x\"},"
                    " \"devices\": {\"K @ L\": {\"score_keys\": \"nowhere\"}}}");
        const Settings s = Settings::load(path);
        QCOMPARE(s.timing.value("goal_flashes"), 10.0);
        QCOMPARE(s.timing.value("go_seconds"), 0.8);
        QCOMPARE(s.devices.value("K @ L").scoreKeys, QString("split"));
        QVERIFY(s.devices.value("K @ L").on);
    }

    void takesOverTheSingleKeyboardOfOlderSettings()
    {
        QTemporaryDir dir;
        const QString path = dir.path() + "/s.json";
        write(path, "{\"keyboard\": {\"name\": \"K\", \"location\": \"HID: 4\","
                    " \"boost_keys\": \"digits\", \"score_keys\": \"numpad\","
                    " \"max_writes_per_second\": 5, \"preview_on_keyboard\": false,"
                    " \"after_game\": \"P\"}}");
        const Settings s = Settings::load(path);
        QVERIFY((s.devices.value("K @ HID: 4") == device(true, "digits", "numpad")));
        QCOMPARE(s.maxWritesPerSecond, 5.0);
        QVERIFY(!s.previewOnDevices);
        QCOMPARE(s.afterGame, QString("P"));
    }

    void badSettingsAreExplainedAndIgnored()
    {
        QTemporaryDir dir;
        const QString path = dir.path() + "/s.json";
        write(path, "{ nope");
        QString error;
        const Settings s = Settings::load(path, &error);
        QVERIFY(error.contains(path));
        QCOMPARE(s.colors.value("blue"), Rgb(0x0040FF));
        write(path, R"({"colors": {"blue": "nope", "colours": "x", "orange": "00ff00"},
                        "effects": {"boost": 1, "score": false}})");
        error.clear();
        const Settings t = Settings::load(path, &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(t.colors.value("blue"), Rgb(0x0040FF));
        QCOMPARE(t.colors.value("orange"), Rgb(0x00FF00));
        QVERIFY(t.enabled.value("boost"));
        QVERIFY(!t.enabled.value("score"));
        QVERIFY(!t.colors.contains("colours"));
    }
};

QTEST_GUILESS_MAIN(TestSetup)
#include "test_setup.moc"
