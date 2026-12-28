// What the keyboard should show: one colour, one colour per LED, or "the base".
#pragma once

#include <QString>
#include <QtGlobal>
#include <vector>

namespace rl {

using Rgb = quint32;  // 0xRRGGBB

constexpr Rgb OFF = 0x000000;

struct Paint {
    enum Kind : quint8 { Base, Solid, Leds };

    Kind kind = Solid;
    Rgb solid = OFF;
    std::vector<Rgb> leds;

    static Paint base() { return {Base, OFF, {}}; }
    static Paint of(Rgb color) { return {Solid, color, {}}; }
    static Paint of(std::vector<Rgb> colors) { return {Leds, OFF, std::move(colors)}; }

    bool isBase() const { return kind == Base; }

    // One colour per LED. A Base paint has no colours of its own: all OFF.
    std::vector<Rgb> expand(int count) const
    {
        if (kind == Leds) {
            std::vector<Rgb> out = leds;
            out.resize(count, OFF);
            return out;
        }
        return std::vector<Rgb>(count, kind == Solid ? solid : OFF);
    }

    bool operator==(const Paint& o) const
    {
        return kind == o.kind && (kind != Solid || solid == o.solid) &&
               (kind != Leds || leds == o.leds);
    }
    bool operator!=(const Paint& o) const { return !(*this == o); }
};

// "FF5000" -> 0xFF5000. Returns false if the text is not 6 hex digits.
bool parseHex(const QString& text, Rgb* out);
QString toHex(Rgb color);

}  // namespace rl
