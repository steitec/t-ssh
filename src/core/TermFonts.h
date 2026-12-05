#pragma once
#include <stdint.h>

// Monospace bitmap fonts for the terminal (X11 misc-fixed, public domain).
// Glyphs 0x20..0xFF (Latin-1), `height` rows per glyph, bit 15 = leftmost pixel.
struct TermFont {
    const char* name;
    uint8_t width;
    uint8_t height;
    const uint16_t* glyphs;

    const uint16_t* glyph(uint8_t c) const {
        if (c < 0x20) c = 0x20;
        return glyphs + (c - 0x20) * height;
    }
};

constexpr int kTermFontCount = 6;
constexpr int kTermFontMaxHeight = 20;
extern const TermFont kTermFonts[kTermFontCount];

// Box drawing U+2500..U+257F: 2 bits per direction (bits 0-1 up, 2-3 right, 4-5 down,
// 6-7 left); 0 none, 1 light, 2 heavy, 3 double.
extern const uint8_t kBoxLines[128];
