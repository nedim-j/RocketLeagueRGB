// The plugin's settings, stored as JSON next to OpenRGB's own.
#pragma once

#include "Engine.h"

#include <QHash>
#include <QString>

namespace rl {

inline const QString AUTO_PROFILE = QString();
inline const QString NO_PROFILE = QStringLiteral("-");

struct Settings {
    bool effectsOn = true;  // the on/off switch, kept across restarts
    QString primaryId;  // the player, e.g. "Steam|76561190000000000|0"
    QString playerName;
    QString deviceName;  // the keyboard, as OpenRGB names it
    QString deviceLocation;
    QString boostKeys = "function";
    QString scoreKeys = "split";  // "split", "digits" or "numpad"
    double maxWritesPerSecond = 10;  // hard limit; writes might wear the keyboard
    bool previewOnKeyboard = true;
    // The keyboard's lighting after a match: an OpenRGB profile, AUTO_PROFILE
    // (OpenRGB's start profile, else the first with this keyboard) or NO_PROFILE.
    QString afterGame;
    QString host = "127.0.0.1";
    int webPort = 49124;  // 0 switches that connection off
    int tcpPort = 49123;
    int packetRate = 2;  // updates per second from the game, set by "Set up"
    QString gameFile;  // the game file that "Set up" changed
    QHash<QString, Rgb> colors;
    QHash<QString, bool> enabled;
    QHash<QString, bool> teamColored;  // demolitions in the team colours
    QHash<QString, double> timing;  // flashes and lengths, see timingList()

    static Settings defaults();
    // Missing or broken files give the defaults; *error says what was wrong.
    static Settings load(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;

    EngineConfig engineConfig() const;
};

}  // namespace rl
