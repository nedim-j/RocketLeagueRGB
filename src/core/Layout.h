// Where each LED of a device is, and (on keyboards) which key it belongs to.
//
// Built from what OpenRGB knows about a device (zones, matrix maps, LED names),
// but without OpenRGB types, so it can be tested on its own.
#pragma once

#include <QHash>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <vector>

namespace rl {

// A copy of the parts of an OpenRGB zone the layout needs.
struct ZoneInfo {
    QString name;
    int type = 0;  // 0 single, 1 linear, 2 matrix (OpenRGB's zone_type)
    int start = 0;  // first LED of the zone in the device's LED list
    int count = 0;
    int matrixWidth = 0;
    int matrixHeight = 0;
    std::vector<unsigned> matrix;  // row by row; values are LEDs within the zone
};

enum class DeviceKind { Keyboard, Gamepad, Other };

struct DeviceInfo {
    QString name;
    QString location;  // where OpenRGB found it, e.g. "HID: /dev/hidraw4"
    DeviceKind kind = DeviceKind::Keyboard;
    QStringList ledNames;  // one per LED, e.g. "Key: F1"
    std::vector<ZoneInfo> zones;
};

constexpr unsigned NO_LED = 0xFFFFFFFF;

struct Layout {
    QString name;
    int ledCount = 0;
    double width = 0;  // in keys
    double height = 0;
    std::vector<QPointF> pos;  // centre of each LED's key, in keys; x < 0: unknown
    QStringList labels;  // short name per LED for drawing, may be empty
    QHash<QString, int> keys;  // key name ("F1", "Number Pad 0") -> LED
    std::vector<std::vector<int>> rows;  // LEDs of each row, left to right
    bool keysFromTable = false;  // key names came from a built-in table

    bool placed(int led) const { return led >= 0 && led < int(pos.size()) && pos[led].x() >= 0; }
    int led(const QString& key) const { return keys.value(key, -1); }
    // The LED of the key straight below, or -1.
    int below(int led) const;
    int rowOf(int led) const;
};

Layout buildLayout(const DeviceInfo& device);

// How the settings tell devices apart: name and location.
QString deviceId(const DeviceInfo& device);

// A full-size keyboard (the CHERRY MX BOARD 3.0S, as OpenRGB describes it),
// used for previews when no keyboard is found, and in the tests.
DeviceInfo referenceKeyboard();

// Key choices for the boost bar.
struct KeyChoice {
    QString id;  // stored in the settings: "function", "digits", "row:2"
    QString label;  // shown to the user
};
// "fade": the whole device fades from the team colour to the boost colour.
std::vector<KeyChoice> boostChoices(const Layout& layout);
std::vector<int> boostLeds(const Layout& layout, const QString& choice);
// A bar on F1 to F12 where there are such keys; a fade on small devices.
QString defaultBoostKeys(const Layout& layout);

// LEDs for the digits 0 to 9; -1 where the key is missing.
std::vector<int> digitLeds(const Layout& layout);
// Orange's score: the numpad, or the keys below the digits without one.
std::vector<int> numpadLeds(const Layout& layout);

}  // namespace rl
