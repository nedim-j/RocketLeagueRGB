#include "Layout.h"
#include "Paint.h"

#include <QRegularExpression>
#include <cmath>

namespace rl {

namespace {

const QString KEY_PREFIX = QStringLiteral("Key: ");

// The CHERRY MX BOARD 3.0S only names its LEDs "Keyboard LED 12" and so on.
// These positions were read from the keyboard itself (command 0x07, its key
// map); see docs/devices/cherry-mx-board-3.0s-protocol.md.
QHash<QString, int> cherryKeys()
{
    QHash<QString, int> keys;
    keys["Escape"] = 0;
    for (int n = 1; n <= 12; n++)
        keys[QString("F%1").arg(n)] = 12 + 6 * (n - 1);
    for (int n = 1; n <= 9; n++)
        keys[QString::number(n)] = 7 + 6 * (n - 1);
    keys["0"] = 61;
    const int numpad[10] = {113, 106, 112, 118, 105, 111, 117, 104, 110, 116};
    for (int n = 0; n < 10; n++)
        keys[QString("Number Pad %1").arg(n)] = numpad[n];
    return keys;
}

bool isCherry3S(const DeviceInfo& device)
{
    return device.name.contains("MX BOARD 3.0S", Qt::CaseInsensitive) &&
           device.ledNames.size() == 126;
}

QString shortLabel(const QString& key)
{
    static const QHash<QString, QString> names = {
        {"Escape", "Esc"}, {"Backspace", "Bksp"}, {"Caps Lock", "Caps"},
        {"Left Shift", "Shift"}, {"Right Shift", "Shift"}, {"Left Control", "Ctrl"},
        {"Right Control", "Ctrl"}, {"Left Windows", "Win"}, {"Right Windows", "Win"},
        {"Left Alt", "Alt"}, {"Right Alt", "AltGr"}, {"Right Fn", "Fn"}, {"Left Fn", "Fn"},
        {"Print Screen", "PrtSc"}, {"Scroll Lock", "ScrLk"}, {"Pause/Break", "Pause"},
        {"Insert", "Ins"}, {"Page Up", "PgUp"}, {"Page Down", "PgDn"}, {"Delete", "Del"},
        {"Up Arrow", "↑"}, {"Down Arrow", "↓"}, {"Left Arrow", "←"}, {"Right Arrow", "→"},
        {"Num Lock", "Num"}, {"Space", "Space"}, {"Enter", "Enter"}, {"Menu", "Menu"},
        {"Number Pad Enter", "Ent"}, {"Number Pad .", "."}, {"Number Pad /", "/"},
        {"Number Pad *", "*"}, {"Number Pad -", "-"}, {"Number Pad +", "+"},
    };
    if (names.contains(key))
        return names[key];
    QString label = key;
    label.remove(QStringLiteral("Number Pad "));
    return label.size() <= 5 ? label : label.left(4);
}

}  // namespace

int Layout::below(int led) const
{
    if (!placed(led))
        return -1;
    const QPointF want = pos[led] + QPointF(0, 1);
    for (int i = 0; i < int(pos.size()); i++) {
        if (placed(i) && std::abs(pos[i].x() - want.x()) < 0.25 &&
            std::abs(pos[i].y() - want.y()) < 0.25)
            return i;
    }
    return -1;
}

int Layout::rowOf(int led) const
{
    for (int r = 0; r < int(rows.size()); r++)
        for (int l : rows[r])
            if (l == led)
                return r;
    return -1;
}

Layout buildLayout(const DeviceInfo& device)
{
    Layout layout;
    layout.name = device.name;
    int count = device.ledNames.size();
    for (const ZoneInfo& zone : device.zones)
        count = std::max(count, zone.start + zone.count);
    layout.ledCount = count;
    layout.pos.assign(count, QPointF(-1, -1));
    for (int i = 0; i < count; i++)
        layout.labels << QString();

    double y = 0;
    std::vector<bool> handled(device.zones.size(), false);
    for (size_t z = 0; z < device.zones.size(); z++) {
        const ZoneInfo& zone = device.zones[z];
        const int w = zone.matrixWidth, h = zone.matrixHeight;
        if (zone.type != 2 || w <= 0 || h <= 0 || int(zone.matrix.size()) != w * h)
            continue;
        handled[z] = true;
        for (int r = 0; r < h; r++) {
            std::vector<int> row;
            for (int c = 0; c < w; c++) {
                const unsigned value = zone.matrix[r * w + c];
                if (value == NO_LED || int(value) >= zone.count)
                    continue;
                const int led = zone.start + int(value);
                if (led >= count || layout.placed(led))
                    continue;
                layout.pos[led] = QPointF(c + 0.5, y + r + 0.5);
                row.push_back(led);
            }
            if (!row.empty())
                layout.rows.push_back(row);
        }
        y += h;
        layout.width = std::max(layout.width, double(w));
    }
    // Everything else (light bars, logos, keyboards without a matrix): one row each.
    for (size_t z = 0; z < device.zones.size(); z++) {
        const ZoneInfo& zone = device.zones[z];
        if (handled[z] || zone.count <= 0)
            continue;
        std::vector<int> row;
        for (int led = zone.start; led < zone.start + zone.count && led < count; led++)
            if (!layout.placed(led))
                row.push_back(led);
        if (row.empty())
            continue;
        const double width = layout.width > 0 ? layout.width : double(row.size());
        const double step = width / row.size();
        for (size_t i = 0; i < row.size(); i++)
            layout.pos[row[i]] = QPointF((i + 0.5) * step, y + 0.5);
        layout.rows.push_back(row);
        layout.width = std::max(layout.width, width);
        y += 1;
    }
    layout.height = y;

    for (int i = 0; i < device.ledNames.size() && i < count; i++) {
        const QString& name = device.ledNames[i];
        if (name.startsWith(KEY_PREFIX))
            layout.keys.insert(name.mid(KEY_PREFIX.size()), i);
    }
    if (layout.keys.isEmpty() && isCherry3S(device)) {
        layout.keys = cherryKeys();
        layout.keysFromTable = true;
    }
    for (auto it = layout.keys.cbegin(); it != layout.keys.cend(); ++it)
        if (it.value() >= 0 && it.value() < count)
            layout.labels[it.value()] = shortLabel(it.key());
    return layout;
}

DeviceInfo referenceKeyboard()
{
    static const unsigned NA = NO_LED;
    static const unsigned map[6][21] = {
        {0, NA, 12, 18, 24, 30, 36, 42, 48, 54, 60, 66, 72, 78, 84, 90, 96, 102, 108, 114, 120},
        {1, 7, 13, 19, 25, 31, 37, 43, 49, 55, 61, 67, 73, 79, 85, 91, 97, 103, 109, 115, 121},
        {2, 8, 14, 20, 26, 32, 38, 44, 50, 56, 62, 68, 74, 80, 86, 92, 98, 104, 110, 116, NA},
        {3, 9, 15, 21, 27, 33, 39, 45, 51, 57, 63, 69, 75, 81, NA, NA, NA, 105, 111, 117, 122},
        {4, 10, 16, 22, 28, 34, 40, 46, 52, 58, 64, 70, NA, 82, NA, 94, NA, 106, 112, 118, NA},
        {5, 11, 17, NA, NA, NA, 41, NA, NA, NA, 65, 71, 77, 83, 89, 95, 101, 113, NA, 119, 124},
    };
    DeviceInfo device;
    device.name = "Cherry Keyboard MX BOARD 3.0S FL RGB";
    for (int i = 0; i < 126; i++)
        device.ledNames << QString("Keyboard LED %1").arg(i);
    ZoneInfo zone;
    zone.name = "Keyboard";
    zone.type = 2;
    zone.start = 0;
    zone.count = 126;
    zone.matrixWidth = 21;
    zone.matrixHeight = 6;
    for (const auto& row : map)
        zone.matrix.insert(zone.matrix.end(), std::begin(row), std::end(row));
    device.zones.push_back(zone);
    return device;
}

static std::vector<int> found(const Layout& layout, const QStringList& keys)
{
    std::vector<int> leds;
    for (const QString& key : keys)
        if (layout.led(key) >= 0)
            leds.push_back(layout.led(key));
    return leds;
}

static QStringList functionKeys()
{
    QStringList keys;
    for (int n = 1; n <= 12; n++)
        keys << QString("F%1").arg(n);
    return keys;
}

static QStringList digitRow()
{
    return {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
}

QString deviceId(const DeviceInfo& device)
{
    return device.name + " @ " + device.location;
}

QString defaultBoostKeys(const Layout& layout)
{
    if (found(layout, functionKeys()).size() >= 10)
        return "function";
    return layout.ledCount <= 8 ? "fade" : "row:0";
}

std::vector<KeyChoice> boostChoices(const Layout& layout)
{
    std::vector<KeyChoice> choices;
    if (found(layout, functionKeys()).size() >= 10)
        choices.push_back({"function", "F1 to F12"});
    if (found(layout, digitRow()).size() == 10)
        choices.push_back({"digits", "Number row, 1 to 0"});
    for (size_t r = 0; r < layout.rows.size(); r++)
        choices.push_back({QString("row:%1").arg(r),
                           QString("Row %1, whole row (%2 lights)").arg(r + 1).arg(layout.rows[r].size())});
    choices.push_back({"fade", "Whole device, fading with boost"});
    return choices;
}

std::vector<int> boostLeds(const Layout& layout, const QString& choice)
{
    std::vector<int> leds;
    if (choice == "fade")
        return leds;
    if (choice == "function")
        leds = found(layout, functionKeys());
    else if (choice == "digits")
        leds = found(layout, digitRow());
    else if (choice.startsWith("row:")) {
        const int r = choice.mid(4).toInt();
        if (r >= 0 && r < int(layout.rows.size()))
            leds = layout.rows[r];
    }
    if (leds.empty() && choice != "function")
        leds = found(layout, functionKeys());
    if (leds.empty() && !layout.rows.empty())
        leds = layout.rows.front();
    return leds;
}

std::vector<int> digitLeds(const Layout& layout)
{
    std::vector<int> leds;
    for (int n = 0; n < 10; n++)
        leds.push_back(layout.led(QString::number(n)));
    return leds;
}

std::vector<int> numpadLeds(const Layout& layout)
{
    std::vector<int> leds;
    bool complete = true;
    for (int n = 0; n < 10; n++) {
        leds.push_back(layout.led(QString("Number Pad %1").arg(n)));
        complete = complete && leds.back() >= 0;
    }
    if (complete)
        return leds;
    const std::vector<int> digits = digitLeds(layout);
    for (int n = 0; n < 10; n++)
        leds[n] = layout.below(digits[n]);
    return leds;
}

bool parseHex(const QString& text, Rgb* out)
{
    static const QRegularExpression hex("^[0-9A-Fa-f]{6}$");
    if (!hex.match(text).hasMatch())
        return false;
    *out = text.toUInt(nullptr, 16);
    return true;
}

QString toHex(Rgb color)
{
    return QString("%1").arg(color & 0xFFFFFF, 6, 16, QChar('0')).toUpper();
}

}  // namespace rl
