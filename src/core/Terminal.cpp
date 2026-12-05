#include "Terminal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif

namespace {
void* termAlloc(size_t bytes) {
#ifdef ARDUINO
    // The cell buffers (history!) live in PSRAM when there is one.
    void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
#endif
    return malloc(bytes);
}

int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

bool isWide(uint32_t cp) {
    return (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF && cp != 0x303F) ||
           (cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE4F) ||
           (cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x1F300 && cp <= 0x1F64F) ||
           (cp >= 0x1F680 && cp <= 0x1F6FF) || (cp >= 0x1F900 && cp <= 0x1F9FF) ||
           (cp >= 0x1FA70 && cp <= 0x1FAFF) || (cp >= 0x20000 && cp <= 0x3FFFD);
}

bool isZeroWidth(uint32_t cp) {
    return (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x1DC0 && cp <= 0x1DFF) ||
           (cp >= 0x20D0 && cp <= 0x20FF) || (cp >= 0xFE20 && cp <= 0xFE2F) || (cp >= 0x200B && cp <= 0x200F) ||
           (cp >= 0x2060 && cp <= 0x2064) || (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0xE0100 && cp <= 0xE01EF);
}

// DEC special graphics ('0' charset) for 0x5F..0x7E, as Unicode.
const uint16_t kDecGraphics[32] = {
    0x0020, 0x25C6, 0x2592, 0x0020, 0x0020, 0x0020, 0x0020, 0x00B0,  // _ ` a b c d e f
    0x00B1, 0x0020, 0x0020, 0x2518, 0x2510, 0x250C, 0x2514, 0x253C,  // g h i j k l m n
    0x2500, 0x2500, 0x2500, 0x2500, 0x005F, 0x251C, 0x2524, 0x2534,  // o p q r s t u v
    0x252C, 0x2502, 0x003C, 0x003E, 0x0070, 0x0023, 0x00A3, 0x00B7,  // w x y z { | } ~
};

const uint8_t kCubeLevels[6] = {0, 95, 135, 175, 215, 255};
const uint32_t kBasic16[16] = {
    0x000000, 0xCD3131, 0x0DBC79, 0xE5E510, 0x3B78FF, 0xBC3FBC, 0x11A8CD, 0xE5E5E5,
    0x767676, 0xF14C4C, 0x23D18B, 0xF5F543, 0x5C9DFF, 0xD670D6, 0x29B8DB, 0xFFFFFF,
};

uint32_t paletteRgb(uint8_t i) {
    if (i < 16) return kBasic16[i];
    if (i < 232) {
        const int n = i - 16;
        return (kCubeLevels[n / 36] << 16) | (kCubeLevels[(n / 6) % 6] << 8) | kCubeLevels[n % 6];
    }
    const uint8_t g = 8 + 10 * (i - 232);
    return (g << 16) | (g << 8) | g;
}
}  // namespace

uint16_t terminalColor565(uint8_t index) {
    const uint32_t c = paletteRgb(index);
    return static_cast<uint16_t>(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}

uint8_t terminalNearestColor(uint8_t r, uint8_t g, uint8_t b) {
    auto cubeIdx = [](int v) {
        int best = 0;
        for (int i = 1; i < 6; ++i)
            if (abs(kCubeLevels[i] - v) < abs(kCubeLevels[best] - v)) best = i;
        return best;
    };
    const int ri = cubeIdx(r), gi = cubeIdx(g), bi = cubeIdx(b);
    auto dist = [&](uint32_t c) {
        const int dr = static_cast<int>((c >> 16) & 0xFF) - r;
        const int dg = static_cast<int>((c >> 8) & 0xFF) - g;
        const int db = static_cast<int>(c & 0xFF) - b;
        return dr * dr + dg * dg + db * db;
    };
    uint8_t best = static_cast<uint8_t>(16 + ri * 36 + gi * 6 + bi);
    int bestD = dist(paletteRgb(best));
    const int avg = (r + g + b) / 3;
    int gi2 = clampi((avg - 8 + 5) / 10, 0, 23);
    const uint8_t grey = static_cast<uint8_t>(232 + gi2);
    if (dist(paletteRgb(grey)) < bestD) best = grey;
    return best;
}

// ---------------------------------------------------------------------------------------------

Terminal::Terminal(int cols, int rows, int scrollback) {
    allocate(cols, rows, scrollback);
    reset();
}

Terminal::~Terminal() { freeBuffers(); }

void Terminal::freeBuffers() {
    free(buf_);
    free(alt_);
    buf_ = alt_ = nullptr;
}

void Terminal::allocate(int cols, int rows, int scrollback) {
    cols_ = cols < 2 ? 2 : cols;
    rows_ = rows < 2 ? 2 : rows;
    scrollbackMax_ = scrollback < 0 ? 0 : scrollback;
    ringSize_ = rows_ + scrollbackMax_;
    buf_ = static_cast<Cell*>(termAlloc(sizeof(Cell) * cols_ * ringSize_));
    alt_ = static_cast<Cell*>(termAlloc(sizeof(Cell) * cols_ * rows_));
    dirty_.assign(rows_, true);
}

Cell Terminal::blank() const { return Cell{' ', kDefaultFg, bg_, 0}; }

void Terminal::clearCells(Cell* c, int n) const {
    const Cell b = blank();
    for (int i = 0; i < n; ++i) c[i] = b;
}

Cell* Terminal::row(int y) const {
    if (altActive_) return alt_ + static_cast<size_t>(y) * cols_;
    return line((screenStart_ + y) % ringSize_);
}

const Cell* Terminal::screenRow(int y) const { return row(y); }

const Cell* Terminal::viewRow(int y) const {
    if (viewOffset_ == 0 || altActive_) return row(y);
    return line(((screenStart_ - viewOffset_ + y) % ringSize_ + ringSize_) % ringSize_);
}

bool Terminal::anyDirty() const {
    for (bool d : dirty_)
        if (d) return true;
    return false;
}

void Terminal::clearDirty() { dirty_.assign(rows_, false); }
void Terminal::markAllDirty() { dirty_.assign(rows_, true); }

void Terminal::scrollView(int delta) {
    const int v = clampi(viewOffset_ + delta, 0, historySize());
    if (v != viewOffset_) {
        viewOffset_ = v;
        markAllDirty();
    }
}

void Terminal::scrollToBottom() { scrollView(-viewOffset_); }

bool Terminal::takeBell() {
    const bool b = bell_;
    bell_ = false;
    return b;
}

std::string Terminal::takeResponse() {
    std::string r;
    r.swap(response_);
    return r;
}

std::string Terminal::rowText(int y) const {
    const Cell* r = row(y);
    std::string s;
    for (int x = 0; x < cols_; ++x) {
        const uint16_t c = r[x].ch;
        if (c == kGlyphWideTail) continue;
        if (c < 0x80) s += static_cast<char>(c);
        else if (c < 0x100) s += '?';
        else s += '+';
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

void Terminal::reset() {
    fg_ = kDefaultFg;
    bg_ = kDefaultBg;
    attr_ = 0;
    for (int i = 0; i < ringSize_; ++i) clearCells(line(i), cols_);
    clearCells(alt_, cols_ * rows_);
    screenStart_ = 0;
    histCount_ = 0;
    viewOffset_ = 0;
    cx_ = cy_ = 0;
    wrapPending_ = false;
    top_ = 0;
    bottom_ = rows_ - 1;
    originMode_ = false;
    autoWrap_ = true;
    cursorVisible_ = true;
    appCursor_ = false;
    bracketedPaste_ = false;
    altActive_ = false;
    g0_ = g1_ = 'B';
    gl_ = 0;
    saved_ = Saved();
    state_ = State::Ground;
    utf8Left_ = 0;
    title_.clear();
    markAllDirty();
}

void Terminal::resize(int cols, int rows) {
    if (cols == cols_ && rows == rows_) return;
    Cell* oldBuf = buf_;
    Cell* oldAlt = alt_;
    const int oldCols = cols_, oldRows = rows_, oldRing = ringSize_, oldStart = screenStart_;
    const bool wasAlt = altActive_;
    buf_ = alt_ = nullptr;
    allocate(cols, rows, scrollbackMax_);

    // keep the cursor row on screen: drop rows at the top if the screen gets shorter
    const int shift = cy_ - (rows_ - 1) > 0 ? cy_ - (rows_ - 1) : 0;
    const int copyCols = oldCols < cols_ ? oldCols : cols_;
    for (int i = 0; i < ringSize_; ++i) clearCells(line(i), cols_);
    clearCells(alt_, cols_ * rows_);
    screenStart_ = 0;
    histCount_ = 0;
    viewOffset_ = 0;
    for (int y = 0; y < rows_ && y + shift < oldRows; ++y) {
        const Cell* srcMain = oldBuf + static_cast<size_t>((oldStart + y + shift) % oldRing) * oldCols;
        const Cell* srcAlt = oldAlt + static_cast<size_t>(y + shift) * oldCols;
        memcpy(line(y), srcMain, sizeof(Cell) * copyCols);
        memcpy(alt_ + static_cast<size_t>(y) * cols_, srcAlt, sizeof(Cell) * copyCols);
    }
    free(oldBuf);
    free(oldAlt);
    altActive_ = wasAlt;
    cy_ = clampi(cy_ - shift, 0, rows_ - 1);
    cx_ = clampi(cx_, 0, cols_ - 1);
    wrapPending_ = false;
    top_ = 0;
    bottom_ = rows_ - 1;
    saved_.x = clampi(saved_.x, 0, cols_ - 1);
    saved_.y = clampi(saved_.y, 0, rows_ - 1);
    markAllDirty();
}

// --- parser --------------------------------------------------------------------------------

void Terminal::write(const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; ++i) byte(data[i]);
}

void Terminal::byte(uint8_t b) {
    switch (state_) {
        case State::Ground:
            if (utf8Left_ > 0) {
                if ((b & 0xC0) == 0x80) {
                    utf8Cp_ = (utf8Cp_ << 6) | (b & 0x3F);
                    if (--utf8Left_ == 0) print(utf8Cp_);
                    return;
                }
                utf8Left_ = 0;
                print('?');
            }
            if (b < 0x20) control(b);
            else if (b == 0x7F) return;
            else if (b < 0x80) print(b);
            else if ((b & 0xE0) == 0xC0) { utf8Cp_ = b & 0x1F; utf8Left_ = 1; }
            else if ((b & 0xF0) == 0xE0) { utf8Cp_ = b & 0x0F; utf8Left_ = 2; }
            else if ((b & 0xF8) == 0xF0) { utf8Cp_ = b & 0x07; utf8Left_ = 3; }
            else print('?');
            return;

        case State::Escape:
            if (b < 0x20) { control(b); return; }
            if (b >= 0x20 && b <= 0x2F) { inter_ = static_cast<char>(b); state_ = State::EscInter; return; }
            if (b == '[') {
                state_ = State::Csi;
                nParams_ = 1;
                params_[0] = -1;
                private_ = 0;
                inter_ = 0;
                return;
            }
            if (b == ']') { osc_.clear(); state_ = State::Osc; return; }
            if (b == 'P' || b == 'X' || b == '^' || b == '_') { state_ = State::Str; return; }
            state_ = State::Ground;
            escDispatch(b);
            return;

        case State::EscInter:
            if (b < 0x20) { control(b); return; }
            if (b <= 0x2F) { inter_ = static_cast<char>(b); return; }
            state_ = State::Ground;
            escDispatch(b);
            return;

        case State::Csi:
            if (b < 0x20) { control(b); return; }
            if (b >= '0' && b <= '9') {
                int& p = params_[nParams_ - 1];
                if (p < 0) p = 0;
                if (p < 100000) p = p * 10 + (b - '0');
            } else if (b == ';' || b == ':') {
                if (nParams_ < kMaxParams) params_[nParams_++] = -1;
            } else if (b >= 0x3C && b <= 0x3F) {
                private_ = static_cast<char>(b);
            } else if (b >= 0x20 && b <= 0x2F) {
                inter_ = static_cast<char>(b);
            } else if (b >= 0x40 && b <= 0x7E) {
                state_ = State::Ground;
                csiDispatch(b);
            }
            return;

        case State::Osc:
            if (b == 0x07) { state_ = State::Ground; oscDispatch(); }
            else if (b == 0x1B) state_ = State::OscEsc;
            else if (osc_.size() < 256) osc_ += static_cast<char>(b);
            return;

        case State::OscEsc:
            oscDispatch();
            state_ = State::Ground;
            if (b != '\\') { control(0x1B); byte(b); }
            return;

        case State::Str:
            if (b == 0x1B) state_ = State::StrEsc;
            else if (b == 0x07) state_ = State::Ground;
            return;

        case State::StrEsc:
            state_ = State::Ground;
            if (b != '\\') { control(0x1B); byte(b); }
            return;
    }
}

void Terminal::control(uint8_t b) {
    switch (b) {
        case 0x07: bell_ = true; break;
        case 0x08:
            if (cx_ >= cols_) cx_ = cols_ - 1;
            if (cx_ > 0) cx_--;
            wrapPending_ = false;
            break;
        case 0x09:
            cx_ = clampi((cx_ / 8 + 1) * 8, 0, cols_ - 1);
            wrapPending_ = false;
            break;
        case 0x0A:
        case 0x0B:
        case 0x0C: lineFeed(); break;
        case 0x0D:
            cx_ = 0;
            wrapPending_ = false;
            break;
        case 0x0E: gl_ = 1; break;
        case 0x0F: gl_ = 0; break;
        case 0x18:
        case 0x1A: state_ = State::Ground; break;
        case 0x1B:
            state_ = State::Escape;
            inter_ = 0;
            break;
        default: break;
    }
}

void Terminal::escDispatch(uint8_t b) {
    if (inter_) {
        const char in = inter_;
        inter_ = 0;
        if (in == '(') g0_ = b;
        else if (in == ')') g1_ = b;
        else if (in == '#' && b == '8') {  // DECALN: fill with 'E'
            for (int y = 0; y < rows_; ++y) {
                Cell* r = row(y);
                for (int x = 0; x < cols_; ++x) r[x] = Cell{'E', kDefaultFg, kDefaultBg, 0};
            }
            markAllDirty();
        }
        return;
    }
    switch (b) {
        case '7': saveCursor(); break;
        case '8': restoreCursor(); break;
        case 'D': lineFeed(); break;
        case 'E': cx_ = 0; lineFeed(); break;
        case 'M': reverseIndex(); break;
        case 'c': reset(); break;
        case 'Z': response_ += "\x1b[?1;2c"; break;
        default: break;  // '=', '>' keypad modes, 'H' tab set: ignored
    }
}

int Terminal::param(int i, int def) const {
    return (i < nParams_ && params_[i] >= 0) ? params_[i] : def;
}

void Terminal::csiDispatch(uint8_t b) {
    if (inter_ == '!' && b == 'p') {  // DECSTR soft reset
        fg_ = kDefaultFg; bg_ = kDefaultBg; attr_ = 0;
        top_ = 0; bottom_ = rows_ - 1;
        originMode_ = false; autoWrap_ = true; cursorVisible_ = true; appCursor_ = false;
        g0_ = g1_ = 'B'; gl_ = 0;
        return;
    }
    if (inter_) return;  // e.g. "CSI n SP q" cursor style
    if (private_ == '?') {
        if (b == 'h' || b == 'l')
            for (int i = 0; i < nParams_; ++i) setMode(true, param(i, 0), b == 'h');
        else if (b == 'J') eraseInDisplay(param(0, 0));
        else if (b == 'K') eraseInLine(param(0, 0));
        return;
    }
    if (private_ == '>') {
        if (b == 'c') response_ += "\x1b[>0;10;1c";
        return;
    }
    if (private_) return;

    const int n = param(0, 1) < 1 ? 1 : param(0, 1);
    if (cx_ >= cols_) cx_ = cols_ - 1;
    switch (b) {
        case '@': insertChars(n); break;
        case 'A': cy_ = clampi(cy_ - n, cy_ >= top_ ? top_ : 0, rows_ - 1); wrapPending_ = false; break;
        case 'B':
        case 'e': cy_ = clampi(cy_ + n, 0, cy_ <= bottom_ ? bottom_ : rows_ - 1); wrapPending_ = false; break;
        case 'C':
        case 'a': cx_ = clampi(cx_ + n, 0, cols_ - 1); wrapPending_ = false; break;
        case 'D': cx_ = clampi(cx_ - n, 0, cols_ - 1); wrapPending_ = false; break;
        case 'E': cy_ = clampi(cy_ + n, 0, cy_ <= bottom_ ? bottom_ : rows_ - 1); cx_ = 0; wrapPending_ = false; break;
        case 'F': cy_ = clampi(cy_ - n, cy_ >= top_ ? top_ : 0, rows_ - 1); cx_ = 0; wrapPending_ = false; break;
        case 'G':
        case '`': cx_ = clampi(n - 1, 0, cols_ - 1); wrapPending_ = false; break;
        case 'H':
        case 'f': setCursor(param(1, 1) - 1, param(0, 1) - 1); break;
        case 'I': for (int i = 0; i < n; ++i) control(0x09); break;
        case 'Z': cx_ = clampi(((cx_ - 1) / 8 - (n - 1)) * 8, 0, cols_ - 1); wrapPending_ = false; break;
        case 'J': eraseInDisplay(param(0, 0)); break;
        case 'K': eraseInLine(param(0, 0)); break;
        case 'L': if (cy_ >= top_ && cy_ <= bottom_) { scrollDown(cy_, bottom_, n); cx_ = 0; } break;
        case 'M': if (cy_ >= top_ && cy_ <= bottom_) { scrollUp(cy_, bottom_, n); cx_ = 0; } break;
        case 'P': deleteChars(n); break;
        case 'X': {
            Cell* r = row(cy_);
            clearCells(r + cx_, n < cols_ - cx_ ? n : cols_ - cx_);
            markDirty(cy_);
            break;
        }
        case 'S': scrollUp(top_, bottom_, n); break;
        case 'T': if (nParams_ <= 1) scrollDown(top_, bottom_, n); break;
        case 'b': for (int i = 0; i < n && i < 4096; ++i) print(lastPrinted_); break;
        case 'c': if (param(0, 0) == 0) response_ += "\x1b[?1;2c"; break;
        case 'd': {
            const int y = n - 1 + (originMode_ ? top_ : 0);
            cy_ = clampi(y, originMode_ ? top_ : 0, originMode_ ? bottom_ : rows_ - 1);
            wrapPending_ = false;
            break;
        }
        case 'm': sgr(); break;
        case 'n':
            if (param(0, 0) == 5) response_ += "\x1b[0n";
            else if (param(0, 0) == 6) {
                char buf[24];
                snprintf(buf, sizeof(buf), "\x1b[%d;%dR", cy_ + 1 - (originMode_ ? top_ : 0), cx_ + 1);
                response_ += buf;
            }
            break;
        case 'r': {
            const int t = param(0, 1) - 1;
            int bo = param(1, rows_) - 1;
            if (bo >= rows_ || bo < 0) bo = rows_ - 1;
            if (t >= 0 && t < bo) {
                top_ = t;
                bottom_ = bo;
                setCursor(0, 0);
            }
            break;
        }
        case 's': saveCursor(); break;
        case 'u': restoreCursor(); break;
        default: break;  // 'h'/'l' ANSI modes, 'g' tab clear, 't' window ops: ignored
    }
}

void Terminal::oscDispatch() {
    // "0;title" or "2;title" sets the window title; the rest (colours, clipboard) is ignored
    if (osc_.size() >= 2 && (osc_[0] == '0' || osc_[0] == '2') && osc_[1] == ';') title_ = osc_.substr(2);
    osc_.clear();
}

uint16_t Terminal::mapGlyph(uint32_t cp) const {
    if (cp >= 0x20 && cp < 0x100) return static_cast<uint16_t>(cp);
    if (cp >= 0x2500 && cp <= 0x257F) return static_cast<uint16_t>(kGlyphBox + (cp - 0x2500));
    if (cp >= 0x2580 && cp <= 0x259F) return static_cast<uint16_t>(kGlyphBlock + (cp - 0x2580));
    switch (cp) {
        case 0x25C6: case 0x2666: return kGlyphDiamond;
        case 0x2022: case 0x2219: case 0x22C5: return 0xB7;
        case 0x2018: case 0x2019: case 0x201B: case 0x2032: return '\'';
        case 0x201C: case 0x201D: case 0x2033: return '"';
        case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2015: case 0x2212: return '-';
        case 0x2026: return '.';
        case 0x2190: case 0x25C0: case 0x25C2: case 0x2039: return '<';
        case 0x2192: case 0x25B6: case 0x25B8: case 0x203A: return '>';
        case 0x2191: case 0x25B2: case 0x25B4: return '^';
        case 0x2193: case 0x25BC: case 0x25BE: return 'v';
        case 0x2264: return '<';
        case 0x2265: return '>';
        case 0x2260: return '#';
        case 0x03C0: return 'p';
        case 0x20AC: return 0xA4;
        case 0x2713: case 0x2714: return 'v';
        case 0x2717: case 0x2718: return 'x';
        case 0x25CF: case 0x25CB: case 0x25E6: return 'o';
        case 0x25A0: case 0x25AA: return kGlyphBlock + 0x08;  // like ▀█
        default: return '?';
    }
}

void Terminal::print(uint32_t cp) {
    if (isZeroWidth(cp)) return;
    const uint8_t cs = gl_ ? g1_ : g0_;
    if (cs == '0' && cp >= 0x5F && cp <= 0x7E) cp = kDecGraphics[cp - 0x5F];
    lastPrinted_ = cp;
    const int width = isWide(cp) ? 2 : 1;
    const uint16_t glyph = mapGlyph(cp);

    if (wrapPending_ && autoWrap_) {
        cx_ = 0;
        lineFeed();
    }
    wrapPending_ = false;
    if (width == 2 && cx_ >= cols_ - 1) {
        if (autoWrap_) {
            clearCells(row(cy_) + cx_, cols_ - cx_);
            markDirty(cy_);
            cx_ = 0;
            lineFeed();
        } else {
            cx_ = cols_ - 2;
        }
    }
    Cell* r = row(cy_);
    r[cx_] = Cell{glyph, fg_, bg_, attr_};
    if (width == 2) r[cx_ + 1] = Cell{kGlyphWideTail, fg_, bg_, attr_};
    markDirty(cy_);
    cx_ += width;
    if (cx_ >= cols_) {
        cx_ = cols_ - 1;
        wrapPending_ = autoWrap_;
    }
}

// --- operations --------------------------------------------------------------------------

void Terminal::lineFeed() {
    wrapPending_ = false;
    if (cy_ == bottom_) scrollUp(top_, bottom_, 1, /*history*/ true);
    else if (cy_ < rows_ - 1) cy_++;
}

void Terminal::reverseIndex() {
    wrapPending_ = false;
    if (cy_ == top_) scrollDown(top_, bottom_, 1);
    else if (cy_ > 0) cy_--;
}

void Terminal::scrollUp(int top, int bottom, int n, bool history) {
    const int height = bottom - top + 1;
    if (n > height) n = height;
    if (n <= 0) return;
    if (history && !altActive_ && top == 0 && bottom == rows_ - 1) {
        for (int k = 0; k < n; ++k) {
            screenStart_ = (screenStart_ + 1) % ringSize_;
            if (histCount_ < scrollbackMax_) histCount_++;
            if (viewOffset_ > 0 && viewOffset_ < histCount_) viewOffset_++;
            clearCells(row(rows_ - 1), cols_);
        }
        markAllDirty();
        return;
    }
    for (int y = top; y <= bottom - n; ++y) memcpy(row(y), row(y + n), sizeof(Cell) * cols_);
    for (int y = bottom - n + 1; y <= bottom; ++y) clearCells(row(y), cols_);
    for (int y = top; y <= bottom; ++y) markDirty(y);
}

void Terminal::scrollDown(int top, int bottom, int n) {
    const int height = bottom - top + 1;
    if (n > height) n = height;
    if (n <= 0) return;
    for (int y = bottom; y >= top + n; --y) memcpy(row(y), row(y - n), sizeof(Cell) * cols_);
    for (int y = top; y < top + n; ++y) clearCells(row(y), cols_);
    for (int y = top; y <= bottom; ++y) markDirty(y);
}

void Terminal::eraseInDisplay(int mode) {
    switch (mode) {
        case 0:
            eraseInLine(0);
            for (int y = cy_ + 1; y < rows_; ++y) { clearCells(row(y), cols_); markDirty(y); }
            break;
        case 1:
            eraseInLine(1);
            for (int y = 0; y < cy_; ++y) { clearCells(row(y), cols_); markDirty(y); }
            break;
        case 2:
            for (int y = 0; y < rows_; ++y) clearCells(row(y), cols_);
            markAllDirty();
            break;
        case 3:
            histCount_ = 0;
            viewOffset_ = 0;
            markAllDirty();
            break;
        default: break;
    }
}

void Terminal::eraseInLine(int mode) {
    const int x = cx_ >= cols_ ? cols_ - 1 : cx_;
    Cell* r = row(cy_);
    if (mode == 0) clearCells(r + x, cols_ - x);
    else if (mode == 1) clearCells(r, x + 1);
    else if (mode == 2) clearCells(r, cols_);
    markDirty(cy_);
}

void Terminal::insertChars(int n) {
    if (n > cols_ - cx_) n = cols_ - cx_;
    Cell* r = row(cy_);
    memmove(r + cx_ + n, r + cx_, sizeof(Cell) * (cols_ - cx_ - n));
    clearCells(r + cx_, n);
    wrapPending_ = false;
    markDirty(cy_);
}

void Terminal::deleteChars(int n) {
    if (n > cols_ - cx_) n = cols_ - cx_;
    Cell* r = row(cy_);
    memmove(r + cx_, r + cx_ + n, sizeof(Cell) * (cols_ - cx_ - n));
    clearCells(r + cols_ - n, n);
    wrapPending_ = false;
    markDirty(cy_);
}

void Terminal::setCursor(int x, int y) {
    if (originMode_) cy_ = clampi(y + top_, top_, bottom_);
    else cy_ = clampi(y, 0, rows_ - 1);
    cx_ = clampi(x, 0, cols_ - 1);
    wrapPending_ = false;
}

void Terminal::setMode(bool priv, int mode, bool on) {
    if (!priv) return;
    switch (mode) {
        case 1: appCursor_ = on; break;
        case 6: originMode_ = on; setCursor(0, 0); break;
        case 7: autoWrap_ = on; if (!on) wrapPending_ = false; break;
        case 25: cursorVisible_ = on; markDirty(cy_); break;
        case 47:
        case 1047: switchAlt(on, on); break;
        case 1048: if (on) saveCursor(); else restoreCursor(); break;
        case 1049:
            if (on) { saveCursor(); switchAlt(true, true); }
            else { switchAlt(false, false); restoreCursor(); }
            break;
        case 2004: bracketedPaste_ = on; break;
        default: break;  // mouse reporting etc.: not supported
    }
}

void Terminal::switchAlt(bool on, bool clear) {
    if (on == altActive_) return;
    altActive_ = on;
    if (on && clear) {
        const uint8_t keepBg = bg_;
        bg_ = kDefaultBg;
        clearCells(alt_, cols_ * rows_);
        bg_ = keepBg;
    }
    viewOffset_ = 0;
    markAllDirty();
}

void Terminal::sgr() {
    if (nParams_ == 1 && params_[0] < 0) {
        fg_ = kDefaultFg; bg_ = kDefaultBg; attr_ = 0;
        return;
    }
    for (int i = 0; i < nParams_; ++i) {
        const int p = params_[i] < 0 ? 0 : params_[i];
        if (p == 0) { fg_ = kDefaultFg; bg_ = kDefaultBg; attr_ = 0; }
        else if (p == 1) attr_ |= kAttrBold;
        else if (p == 4) attr_ |= kAttrUnderline;
        else if (p == 7) attr_ |= kAttrReverse;
        else if (p == 21 || p == 22) attr_ &= ~kAttrBold;
        else if (p == 24) attr_ &= ~kAttrUnderline;
        else if (p == 27) attr_ &= ~kAttrReverse;
        else if (p >= 30 && p <= 37) fg_ = static_cast<uint8_t>(p - 30);
        else if (p == 39) fg_ = kDefaultFg;
        else if (p >= 40 && p <= 47) bg_ = static_cast<uint8_t>(p - 40);
        else if (p == 49) bg_ = kDefaultBg;
        else if (p >= 90 && p <= 97) fg_ = static_cast<uint8_t>(p - 90 + 8);
        else if (p >= 100 && p <= 107) bg_ = static_cast<uint8_t>(p - 100 + 8);
        else if (p == 38 || p == 48) {
            uint8_t c = 0;
            const int mode = param(i + 1, -1);
            if (mode == 5 && i + 2 < nParams_) {
                c = static_cast<uint8_t>(param(i + 2, 0));
                i += 2;
            } else if (mode == 2 && i + 4 < nParams_) {
                c = terminalNearestColor(static_cast<uint8_t>(param(i + 2, 0)), static_cast<uint8_t>(param(i + 3, 0)),
                                         static_cast<uint8_t>(param(i + 4, 0)));
                i += 4;
            } else {
                break;
            }
            if (p == 38) fg_ = c;
            else bg_ = c;
        }
    }
}

void Terminal::saveCursor() {
    saved_.x = cx_ >= cols_ ? cols_ - 1 : cx_;
    saved_.y = cy_;
    saved_.fg = fg_;
    saved_.bg = bg_;
    saved_.attr = attr_;
    saved_.originMode = originMode_;
    saved_.g0 = g0_;
    saved_.g1 = g1_;
    saved_.gl = gl_;
}

void Terminal::restoreCursor() {
    cx_ = clampi(saved_.x, 0, cols_ - 1);
    cy_ = clampi(saved_.y, 0, rows_ - 1);
    fg_ = saved_.fg;
    bg_ = saved_.bg;
    attr_ = saved_.attr;
    originMode_ = saved_.originMode;
    g0_ = saved_.g0;
    g1_ = saved_.g1;
    gl_ = saved_.gl;
    wrapPending_ = false;
}
