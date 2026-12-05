#pragma once
// VT100/xterm terminal emulator without hardware access (host tests: pio test -e native).
//
// Feed it the bytes from the remote side with write(); read the screen with viewRow(),
// render the rows reported by rowDirty() and call clearDirty(). Bytes the terminal has to
// send back (cursor position report, device attributes) come out of takeResponse().
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

// Glyph codes in Cell::ch: 0..255 = Latin-1, kGlyphBox + n = U+2500 + n (box drawing),
// kGlyphBlock + n = U+2580 + n (block elements), plus a few symbols.
enum : uint16_t {
    kGlyphBox = 0x100,      // 128 codes
    kGlyphBlock = 0x180,    // 32 codes
    kGlyphDiamond = 0x1A0,  // DEC '`'
    kGlyphWideTail = 0x1FF, // right half of a double-width character (drawn as blank)
};

enum CellAttr : uint8_t {
    kAttrBold = 1,
    kAttrUnderline = 2,
    kAttrReverse = 4,
};

struct Cell {
    uint16_t ch;
    uint8_t fg;   // xterm-256 palette index
    uint8_t bg;
    uint8_t attr;
    bool operator==(const Cell& o) const { return ch == o.ch && fg == o.fg && bg == o.bg && attr == o.attr; }
};

constexpr uint8_t kDefaultFg = 7;
constexpr uint8_t kDefaultBg = 0;

class Terminal {
public:
    Terminal(int cols, int rows, int scrollback = 500);
    ~Terminal();
    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    void write(const uint8_t* data, size_t len);
    void write(const std::string& s) { write(reinterpret_cast<const uint8_t*>(s.data()), s.size()); }
    void resize(int cols, int rows);
    void reset();

    int cols() const { return cols_; }
    int rows() const { return rows_; }

    // Row y (0 = top) as shown: the live screen, or history while scrolled back.
    const Cell* viewRow(int y) const;
    // Live screen only (ignores scroll back).
    const Cell* screenRow(int y) const;

    bool rowDirty(int y) const { return dirty_[y]; }
    bool anyDirty() const;
    void clearDirty();
    void markAllDirty();
    void invalidateRow(int y) { markDirty(y); }  // e.g. the cursor moved away

    int cursorX() const { return cx_ >= cols_ ? cols_ - 1 : cx_; }
    int cursorY() const { return cy_; }
    bool cursorVisible() const { return cursorVisible_ && viewOffset_ == 0; }

    // Scroll back: 0 = live screen, n = n lines into the history.
    int viewOffset() const { return viewOffset_; }
    int historySize() const { return altActive_ ? 0 : histCount_; }
    void scrollView(int delta);
    void scrollToBottom();

    bool appCursorKeys() const { return appCursor_; }
    bool bracketedPaste() const { return bracketedPaste_; }
    bool altScreen() const { return altActive_; }
    const std::string& title() const { return title_; }
    bool takeBell();
    std::string takeResponse();

    // Text of a live screen row without trailing blanks (for tests and debugging).
    std::string rowText(int y) const;

private:
    struct Saved {
        int x = 0, y = 0;
        uint8_t fg = kDefaultFg, bg = kDefaultBg, attr = 0;
        bool originMode = false;
        uint8_t g0 = 'B', g1 = 'B', gl = 0;
    };

    enum class State : uint8_t { Ground, Escape, EscInter, Csi, Osc, OscEsc, Str, StrEsc };

    // storage
    Cell* line(int ringIndex) const { return buf_ + static_cast<size_t>(ringIndex) * cols_; }
    Cell* row(int y) const;  // live screen row (main or alternate)
    void allocate(int cols, int rows, int scrollback);
    void freeBuffers();
    Cell blank() const;
    void clearCells(Cell* c, int n) const;

    // parser
    void byte(uint8_t b);
    void control(uint8_t b);
    void escDispatch(uint8_t b);
    void csiDispatch(uint8_t b);
    void oscDispatch();
    void print(uint32_t cp);
    uint16_t mapGlyph(uint32_t cp) const;
    int param(int i, int def) const;

    // operations
    void lineFeed();
    void reverseIndex();
    void scrollUp(int top, int bottom, int n, bool history = false);
    void scrollDown(int top, int bottom, int n);
    void eraseInDisplay(int mode);
    void eraseInLine(int mode);
    void insertChars(int n);
    void deleteChars(int n);
    void setCursor(int x, int y);
    void setMode(bool priv, int mode, bool on);
    void sgr();
    void saveCursor();
    void restoreCursor();
    void switchAlt(bool on, bool clear);
    void markDirty(int y) { if (y >= 0 && y < rows_) dirty_[y] = true; }

    int cols_ = 0, rows_ = 0;
    int scrollbackMax_ = 0;
    int ringSize_ = 0;
    Cell* buf_ = nullptr;     // ring: history + main screen
    Cell* alt_ = nullptr;     // alternate screen
    int screenStart_ = 0;     // ring index of the main screen's top row
    int histCount_ = 0;
    int viewOffset_ = 0;
    std::vector<bool> dirty_;

    int cx_ = 0, cy_ = 0;
    bool wrapPending_ = false;
    uint8_t fg_ = kDefaultFg, bg_ = kDefaultBg, attr_ = 0;
    int top_ = 0, bottom_ = 0;  // scroll region (inclusive)
    bool originMode_ = false, autoWrap_ = true, cursorVisible_ = true;
    bool appCursor_ = false, bracketedPaste_ = false, altActive_ = false;
    uint8_t g0_ = 'B', g1_ = 'B', gl_ = 0;  // charsets: 'B' ASCII, '0' DEC graphics
    Saved saved_;

    State state_ = State::Ground;
    static constexpr int kMaxParams = 16;
    int params_[kMaxParams] = {};
    int nParams_ = 0;
    char private_ = 0;   // '?', '>', '=' or 0
    char inter_ = 0;     // intermediate byte (' ', '!', '(' ...)
    std::string osc_;
    uint32_t utf8Cp_ = 0;
    int utf8Left_ = 0;
    uint32_t lastPrinted_ = ' ';

    std::string title_;
    std::string response_;
    bool bell_ = false;
};

// xterm-256 palette entry as RGB565.
uint16_t terminalColor565(uint8_t index);
// Nearest xterm-256 index for a 24-bit colour.
uint8_t terminalNearestColor(uint8_t r, uint8_t g, uint8_t b);
