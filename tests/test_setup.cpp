// Game setup and settings, ported from tests/test_app.py.
#include "GameSetup.h"
#include "Settings.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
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

class TestSetup : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void findsTheFileTheGameReads()
    {
        for (bool prefix : {true, false}) {
            QTemporaryDir home;
            const QString expected = makeSteam(home.path(), prefix);
            QCOMPARE(game::findSettings(home.path()), expected);
            QCOMPARE(game::findSettings(home.path() + "/nobody"), QString());
        }
    }

    void enableKeepsBackupAndLineEndings()
    {
        QTemporaryDir home;
        const QString path = makeSteam(home.path());
        const game::Result r = game::enable(path, 2);
        QVERIFY(r.ok);
        QVERIFY(r.message.contains("now on"));
        QCOMPARE(read(path), QByteArray(INI).replace("Rate=0", "Rate=2"));
        QCOMPARE(read(path + ".bak"), INI);
        const game::Result again = game::enable(path, 5);
        QVERIFY(again.ok && again.message.contains("already on"));
        write(path, "[x]\n");
        QVERIFY(!game::enable(path).ok);
        QVERIFY(!game::enable(home.path() + "/missing.ini").ok);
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

    void findsTheRunningGame()
    {
        QTemporaryDir proc;
        write(proc.path() + "/1/cmdline", QByteArray("bash\0", 5));
        QVERIFY(!game::running(proc.path()));
        write(proc.path() + "/4242/cmdline", QByteArray("Z:\\RocketLeague.exe\0-x\0", 23));
        QVERIFY(game::running(proc.path()));
    }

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
        s.boostKeys = "row:3";
        s.effectsOn = false;
        s.scoreKeys = "digits";
        s.afterGame = "Evening";
        s.teamColored["demo"] = false;
        s.timing["goal_flashes"] = 7;
        QVERIFY(s.save(path));
        const Settings back = Settings::load(path);
        QCOMPARE(back.colors.value("blue"), Rgb(0x00FF00));
        QCOMPARE(back.colors.value("orange"), Rgb(0xFF5000));
        QVERIFY(!back.enabled.value("boost"));
        QCOMPARE(back.primaryId, QString("Steam|1|0"));
        QCOMPARE(back.boostKeys, QString("row:3"));
        QVERIFY(!back.effectsOn);
        QCOMPARE(back.scoreKeys, QString("digits"));
        QCOMPARE(back.afterGame, QString("Evening"));
        QVERIFY(!back.teamColored.value("demo"));
        QVERIFY(back.teamColored.value("demolished"));
        QCOMPARE(back.timing.value("goal_flashes"), 7.0);
        QCOMPARE(back.timing.value("goal_seconds"), 0.35);
    }

    void timingsOutOfRangeAreClamped()
    {
        QTemporaryDir dir;
        const QString path = dir.path() + "/s.json";
        write(path, "{\"timing\": {\"goal_flashes\": 500, \"go_seconds\": \"x\"},"
                    " \"keyboard\": {\"score_keys\": \"nowhere\"}}");
        const Settings s = Settings::load(path);
        QCOMPARE(s.timing.value("goal_flashes"), 10.0);
        QCOMPARE(s.timing.value("go_seconds"), 0.8);
        QCOMPARE(s.scoreKeys, QString("split"));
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
