#include "TermRender.h"

#include <stdlib.h>

#include <utility>

namespace {
bool blockPixel(int code, int px, int py, int w, int h) {
    static const uint8_t quads[10] = {4, 8, 1, 1 | 4 | 8, 1 | 8, 1 | 2 | 4, 1 | 2 | 8, 2, 2 | 4, 2 | 4 | 8};
    if (code == 0x00) return py < h / 2;
    if (code >= 0x01 && code <= 0x08) return py >= h - (h * code + 4) / 8;
    if (code >= 0x09 && code <= 0x0F) return px < (w * (16 - code) + 4) / 8;
    if (code == 0x10) return px >= w / 2;
    if (code == 0x11) return ((px + py) & 3) == 0;
    if (code == 0x12) return ((px + py) & 1) == 0;
    if (code == 0x13) return ((px + py) & 3) != 0;
    if (code == 0x14) return py < (h / 8 > 0 ? h / 8 : 1);
    if (code == 0x15) return px >= w - (w / 8 > 0 ? w / 8 : 1);
    if (code >= 0x16 && code <= 0x1F) {
        const uint8_t q = quads[code - 0x16];
        const bool right = px >= w / 2, lower = py >= h / 2;
        const uint8_t bit = lower ? (right ? 8 : 4) : (right ? 2 : 1);
        return q & bit;
    }
    return false;
}

// returns true if pixel (px,py) of a box drawing character is set
bool boxPixel(uint8_t lines, int px, int py, int w, int h) {
    const int cx = (w - 1) / 2, cy = (h - 1) / 2;
    auto onLine = [](int v, int c, int weight) {
        switch (weight) {
            case 1: return v == c;
            case 2: return v == c || v == c + 1;
            case 3: return v == c - 1 || v == c + 1;
            default: return false;
        }
    };
    const int up = lines & 3, right = (lines >> 2) & 3, down = (lines >> 4) & 3, left = (lines >> 6) & 3;
    const int vw = up > down ? up : down;  // weight used at the crossing
    const int hw = left > right ? left : right;
    // vertical strokes
    if (up && py <= cy + (hw == 3 ? 1 : 0) && onLine(px, cx, up)) return true;
    if (down && py >= cy - (hw == 3 ? 1 : 0) && onLine(px, cx, down)) return true;
    // horizontal strokes
    if (left && px <= cx + (vw == 3 ? 1 : 0) && onLine(py, cy, left)) return true;
    if (right && px >= cx - (vw == 3 ? 1 : 0) && onLine(py, cy, right)) return true;
    return false;
}

}  // namespace

void renderTermRow(const Terminal& term, int y, const TermFont& font, uint16_t* out, int stride) {
    const Cell* row = term.viewRow(y);
    const int w = font.width, h = font.height;
    const bool cursorHere = term.cursorVisible() && y == term.cursorY();
    const int cursorCol = term.cursorX();
    for (int x = 0; x < term.cols(); ++x) {
        const Cell& c = row[x];
        uint8_t fgi = c.fg;
        if ((c.attr & kAttrBold) && fgi < 8) fgi += 8;
        uint16_t fg = terminalColor565(fgi), bg = terminalColor565(c.bg);
        if (c.attr & kAttrReverse) std::swap(fg, bg);
        if (cursorHere && x == cursorCol) std::swap(fg, bg);
        uint16_t* cellOut = out + x * w;
        const uint16_t ch = c.ch;
        for (int py = 0; py < h; ++py) {
            uint16_t* p = cellOut + py * stride;
            if (ch < 0x100) {
                uint16_t bits = font.glyph(static_cast<uint8_t>(ch))[py];
                if (c.attr & kAttrBold) bits |= bits >> 1;
                for (int px = 0; px < w; ++px) p[px] = (bits & (0x8000 >> px)) ? fg : bg;
            } else if (ch >= kGlyphBox && ch < kGlyphBox + 128) {
                const uint8_t lines = kBoxLines[ch - kGlyphBox];
                for (int px = 0; px < w; ++px) p[px] = boxPixel(lines, px, py, w, h) ? fg : bg;
            } else if (ch >= kGlyphBlock && ch < kGlyphBlock + 32) {
                for (int px = 0; px < w; ++px) p[px] = blockPixel(ch - kGlyphBlock, px, py, w, h) ? fg : bg;
            } else if (ch == kGlyphDiamond) {
                const int cx = (w - 1) / 2, cy = h / 2, r = (w - 1) / 2;
                for (int px = 0; px < w; ++px) p[px] = (abs(px - cx) + abs(py - cy) <= r) ? fg : bg;
            } else {
                for (int px = 0; px < w; ++px) p[px] = bg;
            }
            if ((c.attr & kAttrUnderline) && py == h - 1)
                for (int px = 0; px < w; ++px) p[px] = fg;
        }
    }
}

