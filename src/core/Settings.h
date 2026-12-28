// The plugin's settings, stored as JSON next to OpenRGB's own.
#pragma once

#include "Engine.h"

#include <QHash>
#include <QString>

namespace rl {

inline const QString AUTO_PROFILE = QString();
inline const QString NO_PROFILE = QStringLiteral("-");

// What the plugin does with one device. Devices without an entry get
// defaults that depend on the device (see App::deviceSettings).
struct DeviceSettings {
    bool on = true;
    QString boostKeys;  // see boostChoices(); empty: the device's default
    QString scoreKeys = "split";  // "split", "digits" or "numpad"
    // The device's own effect settings. What is missing comes from the shared
    // ones in Settings.
    QHash<QString, bool> enabled;
    QHash<QString, Rgb> colors;
    QHash<QString, bool> teamColored;
    QHash<QString, double> timing;
    // Send the picture again this often while in a match, for devices other
    // programs change (Steam and a game controller's light bar). 0: never,
    // below 0: the device's default (see App::deviceSettings).
    double repeatSeconds = -1;
    bool operator==(const DeviceSettings& o) const
    {
        return on == o.on && boostKeys == o.boostKeys && scoreKeys == o.scoreKeys &&
               enabled == o.enabled && colors == o.colors && teamColored == o.teamColored &&
               timing == o.timing && repeatSeconds == o.repeatSeconds;
    }
};

struct Settings {
    bool effectsOn = true;  // the on/off switch, kept across restarts
    QString primaryId;  // the player, e.g. "Steam|76561190000000000|0"
    QString playerName;
    QHash<QString, DeviceSettings> devices;  // by deviceId()
    double maxWritesPerSecond = 10;  // per device; hard limit, writes might wear it
    bool previewOnDevices = true;
    // A device's lighting after a match: an OpenRGB profile, AUTO_PROFILE
    // (OpenRGB's start profile, else the first with the device) or NO_PROFILE.
    QString afterGame;
    QString host = "127.0.0.1";
    int webPort = 49124;  // 0 switches that connection off
    int tcpPort = 49123;
    int packetRate = 2;  // updates per second from the game, set by "Set up"
    QString gameFile;  // the game file that "Set up" changed
    // Shared effect settings: used where a device has none of its own, and
    // while no device is in use.
    QHash<QString, Rgb> colors;
    QHash<QString, bool> enabled;
    QHash<QString, bool> teamColored;  // demolitions in the team colours
    QHash<QString, double> timing;  // flashes and lengths, see timingList()

    static Settings defaults();
    // Missing or broken files give the defaults; *error says what was wrong.
    static Settings load(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;

    // The effect settings, with a device's own on top.
    EngineConfig engineConfig(const DeviceSettings& device = {}) const;
};

}  // namespace rl
