#include "TermView.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "KeyBar.h"
#include "KeyEncoder.h"
#include "TermFonts.h"
#include "TermRender.h"
#include "config.h"
#include "hw/Display.h"
#include "hw/Input.h"
#include "storage/Store.h"

namespace {
// colours of the key bar (RGB565)
constexpr uint16_t kBarBg = 0x10A2;       // #141414
constexpr uint16_t kKeyBg = 0x31A6;       // #333333
constexpr uint16_t kKeyFg = 0xFFFF;
constexpr uint16_t kAccent = 0x2D7F;      // teal-blue, active modifier / focus
constexpr uint16_t kWarn = 0xFD20;        // orange

Terminal* term = nullptr;
SshClient* ssh = nullptr;
std::string sessionPassword;
std::string sessionTitle;
const TermFont* termFont = &kTermFonts[1];
int termCols = 53, termRows = 21;
uint16_t* lineBuf = nullptr;
TFT_eSprite* barSprite = nullptr;

int curX = -1, curY = -1;
bool curShown = false;
bool sessionEnded = false;
uint32_t lastRender = 0;

// key bar
struct KeyPos { int16_t x, w; };
KeyPos keyPos[64];
int barWidth = 0;
int barScroll = 0;
int barSel = 0;
bool barMode = false;     // trackball navigates the bar
bool ctrlOn = false, altOn = false;
bool barDirty = true;
std::string barNote;      // replaces the keys (scroll back / ended)

// trackball / touch state
int accX = 0, accY = 0;
bool clickDown = false;
uint32_t clickStart = 0;
bool touchDown = false;
int16_t touchStartX = 0, touchStartY = 0, touchLastY = 0;
int touchStartScroll = 0;
bool touchMoved = false;
bool touchInBar = false;

int termAreaH() { return termRows * termFont->height; }

// --- demo content (screenshots, no SSH) -----------------------------------------------------

std::string demoContent(int variant, int cols, int rows) {
    const std::string prompt = "\x1b[1;32mpi@raspberrypi\x1b[0m:\x1b[1;34m~ $\x1b[0m ";
    std::string s;
    if (variant == 1) {  // htop-like
        s += "\x1b[?1049h\x1b[H";
        const char* names[4] = {"1", "2", "3", "4"};
        const int load[4] = {62, 18, 35, 88};
        for (int i = 0; i < 4; ++i) {
            const int bar = cols - 12;
            const int fill = bar * load[i] / 100;
            s += std::string("\x1b[1;36m  ") + names[i] + "\x1b[0m[";
            for (int k = 0; k < bar; ++k) s += k < fill ? (k < fill * 2 / 3 ? "\x1b[32m|" : "\x1b[31m|") : " ";
            char pct[16];
            snprintf(pct, sizeof(pct), "\x1b[0m%3d%%]\r\n", load[i]);
            s += pct;
        }
        s += "\x1b[1;36m  Mem\x1b[0m[\x1b[32m||||||||||\x1b[34m||\x1b[33m|||\x1b[0m          1.21G/3.70G]\r\n";
        s += "\x1b[1;36m  Tasks:\x1b[0m 41, 112 thr; \x1b[1;32m2\x1b[0m running\r\n";
        s += "\x1b[1;36m  Load average:\x1b[0m 1.02 0.87 0.66\r\n\r\n";
        std::string head = "    PID USER      CPU% MEM%   TIME+  Command";
        head.resize(cols, ' ');
        s += "\x1b[30;42m" + head + "\x1b[0m\r\n";
        const char* procs[] = {"   812 pi         38.2  4.1  2:13.07 python3 app.py",
                               "   455 root       12.5  1.2  0:48.91 /usr/bin/Xorg",
                               "  1022 pi          6.1  0.3  0:01.12 htop",
                               "   301 root        1.3  0.5  0:12.40 /usr/sbin/sshd",
                               "     1 root        0.0  0.3  0:03.88 /sbin/init",
                               "   287 root        0.0  0.2  0:00.71 /lib/systemd/systemd-journald",
                               "   310 avahi       0.0  0.1  0:00.42 avahi-daemon: running"};
        int y = 9;
        for (const char* p : procs) {
            if (y++ >= rows - 1) break;
            std::string l = p;
            if (static_cast<int>(l.size()) > cols) l.resize(cols);
            s += (y == 10 ? "\x1b[30;46m" : "") + l + (y == 10 ? std::string(cols - l.size(), ' ') + "\x1b[0m" : "") + "\r\n";
        }
        s += "\x1b[" + std::to_string(rows) + ";1H";
        const char* keys[] = {"F1", "Help ", "F2", "Setup", "F3", "Search", "F9", "Kill ", "F10", "Quit"};
        for (int i = 0; i < 10; i += 2) s += std::string("\x1b[0m") + keys[i] + "\x1b[30;46m" + keys[i + 1] + "\x1b[0m";
        s += "\x1b[?25l";
    } else if (variant == 2) {  // file manager-like boxes
        s += "\x1b[?1049h\x1b[H\x1b[44m\x1b[2J";
        const int half = cols / 2;
        auto box = [&](int x0, int w, const char* title, const char* const* items, int n, int sel) {
            s += "\x1b[1;" + std::to_string(x0 + 1) + "H\x1b[1;37;44m\xe2\x94\x8c";
            for (int i = 0; i < w - 2; ++i) s += "\xe2\x94\x80";
            s += "\xe2\x94\x90";
            s += "\x1b[1;" + std::to_string(x0 + 3) + "H " + title + " ";
            for (int r = 2; r < rows - 2; ++r) {
                s += "\x1b[" + std::to_string(r) + ";" + std::to_string(x0 + 1) + "H\x1b[1;37;44m\xe2\x94\x82";
                const int idx = r - 2;
                std::string item = idx < n ? items[idx] : "";
                item.resize(w - 2, ' ');
                s += idx == sel ? "\x1b[0;30;46m" + item : "\x1b[0;37;44m" + item;
                s += "\x1b[1;37;44m\xe2\x94\x82";
            }
            s += "\x1b[" + std::to_string(rows - 2) + ";" + std::to_string(x0 + 1) + "H\xe2\x94\x94";
            for (int i = 0; i < w - 2; ++i) s += "\xe2\x94\x80";
            s += "\xe2\x94\x98";
        };
        const char* left[] = {"/..", "/Documents", "/projects", "/scripts", " backup.sh", " config.txt", " notes.md"};
        const char* right[] = {"/..", "/modules", "/css", " config.js", " package.json", " README.md"};
        box(0, half, "~", left, 7, 2);
        box(half, cols - half, "~/projects", right, 6, 3);
        s += "\x1b[" + std::to_string(rows - 1) + ";1H\x1b[0m" + prompt;
        s += "\x1b[" + std::to_string(rows) + ";1H";
        const char* fk[] = {"1", "Help", "3", "View", "4", "Edit", "5", "Copy", "6", "Move", "10", "Quit"};
        for (int i = 0; i < 12; i += 2) s += std::string("\x1b[0m") + fk[i] + "\x1b[30;46m" + fk[i + 1] + " \x1b[0m";
        s += "\x1b[" + std::to_string(rows - 1) + ";20H";
    } else {  // shell
        s += prompt + "ls -l\r\n";
        s += "total 16\r\n";
        s += "drwxr-xr-x 2 pi pi 4096 Dec  5 10:12 \x1b[1;34mDocuments\x1b[0m\r\n";
        s += "drwxr-xr-x 9 pi pi 4096 Dec  4 21:40 \x1b[1;34mprojects\x1b[0m\r\n";
        s += "-rwxr-xr-x 1 pi pi  812 Dec  3 08:55 \x1b[1;32mbackup.sh\x1b[0m\r\n";
        s += "-rw-r--r-- 1 pi pi  211 Dec  5 09:30 notes.md\r\n";
        s += prompt + "df -h /\r\n";
        s += "Filesystem      Size  Used Avail Use% Mounted on\r\n";
        s += "/dev/mmcblk0p2   29G  6.1G   22G  23% /\r\n";
        s += prompt + "uptime\r\n";
        s += " 13:42:07 up 12 days,  3:18,  1 user,  load average: 0.21, 0.18, 0.12\r\n";
        s += prompt + "systemctl status ssh | head -3\r\n";
        s += "\x1b[1;32m\xe2\x97\x8f\x1b[0m ssh.service - OpenBSD Secure Shell server\r\n";
        s += "     Loaded: loaded (/lib/systemd/system/ssh.service; enabled)\r\n";
        s += "     Active: \x1b[1;32mactive (running)\x1b[0m since Sat 2026-11-23\r\n";
        s += prompt;
    }
    return s;
}

// --- terminal rows ---------------------------------------------------------------------------

void drawRow(int y) {
    const int stride = termCols * termFont->width;
    renderTermRow(*term, y, *termFont, lineBuf, stride);
    TFT_eSPI& tft = Display::tft();
    tft.setSwapBytes(true);
    tft.pushImage(0, y * termFont->height, stride, termFont->height, lineBuf);
}

// --- key bar -----------------------------------------------------------------------------

void layoutBar() {
    TFT_eSPI& tft = Display::tft();
    tft.setTextFont(2);
    const BarKey* keys = keyBarKeys();
    int x = 2;
    for (int i = 0; i < keyBarCount() && i < 64; ++i) {
        const char* l = keys[i].label;
        int w = l[0] == '\x7f' ? 24 : tft.textWidth(l) + 12;
        if (w < 24) w = 24;
        keyPos[i] = {static_cast<int16_t>(x), static_cast<int16_t>(w)};
        x += w + 3;
    }
    barWidth = x;
}

void ensureSelVisible() {
    const KeyPos& k = keyPos[barSel];
    if (k.x - barScroll < 2) barScroll = k.x - 2;
    if (k.x + k.w - barScroll > SCREEN_W - 2) barScroll = k.x + k.w - SCREEN_W + 2;
    const int maxScroll = barWidth > SCREEN_W ? barWidth - SCREEN_W : 0;
    barScroll = constrain(barScroll, 0, maxScroll);
}

void drawArrow(TFT_eSprite& s, int cx, int cy, char dir, uint16_t col) {
    switch (dir) {
        case 'U': s.fillTriangle(cx - 5, cy + 3, cx + 5, cy + 3, cx, cy - 4, col); break;
        case 'D': s.fillTriangle(cx - 5, cy - 3, cx + 5, cy - 3, cx, cy + 4, col); break;
        case 'L': s.fillTriangle(cx + 3, cy - 5, cx + 3, cy + 5, cx - 4, cy, col); break;
        default: s.fillTriangle(cx - 3, cy - 5, cx - 3, cy + 5, cx + 4, cy, col); break;
    }
}

void drawBar() {
    TFT_eSprite& s = *barSprite;
    s.fillSprite(kBarBg);
    s.setTextFont(2);
    s.setTextDatum(MC_DATUM);
    if (!barNote.empty()) {
        s.setTextColor(kWarn, kBarBg);
        s.drawString(barNote.c_str(), SCREEN_W / 2, KEYBAR_H / 2);
    } else {
        const BarKey* keys = keyBarKeys();
        for (int i = 0; i < keyBarCount(); ++i) {
            const int x = keyPos[i].x - barScroll, w = keyPos[i].w;
            if (x + w < 0 || x > SCREEN_W) continue;
            const bool active = (keys[i].kind == BarKey::Ctrl && ctrlOn) || (keys[i].kind == BarKey::Alt && altOn);
            const uint16_t bg = active ? kAccent : kKeyBg;
            s.fillRoundRect(x, 2, w, KEYBAR_H - 4, 4, bg);
            if (barMode && i == barSel) s.drawRoundRect(x - 1, 1, w + 2, KEYBAR_H - 2, 5, kAccent);
            if (barMode && i == barSel && !active) s.drawRoundRect(x, 2, w, KEYBAR_H - 4, 4, kAccent);
            const char* l = keys[i].label;
            if (l[0] == '\x7f') drawArrow(s, x + w / 2, KEYBAR_H / 2, l[1], kKeyFg);
            else {
                s.setTextColor(kKeyFg, bg);
                s.drawString(l, x + w / 2, KEYBAR_H / 2);
            }
        }
    }
    Display::tft().setSwapBytes(false);
    s.pushSprite(0, SCREEN_H - KEYBAR_H);
    barDirty = false;
}

void updateBarNote() {
    std::string note;
    if (sessionEnded) note = "Disconnected - press any key";
    else if (term->viewOffset() > 0)
        note = "History -" + std::to_string(term->viewOffset()) + " - tap or type to return";
    if (note != barNote) {
        barNote = note;
        barDirty = true;
    }
}

// --- sending -------------------------------------------------------------------------------

void send(const std::string& s) {
    if (!ssh || s.empty()) return;
    term->scrollToBottom();
    ssh->write(s);
}

void clearModifiers() {
    if (ctrlOn || altOn) barDirty = true;
    ctrlOn = altOn = false;
}

TermView::Result activateKey(int i) {
    const BarKey& k = keyBarKeys()[i];
    switch (k.kind) {
        case BarKey::Key:
            send(encodeKey(k.key, term->appCursorKeys(), altOn));
            clearModifiers();
            break;
        case BarKey::Text:
            send(encodeChar(k.text[0], ctrlOn, altOn));
            clearModifiers();
            break;
        case BarKey::Ctrl: ctrlOn = !ctrlOn; barDirty = true; break;
        case BarKey::Alt: altOn = !altOn; barDirty = true; break;
        case BarKey::Menu: return TermView::Result::Menu;
    }
    return TermView::Result::Running;
}

int barHit(int x) {
    const int bx = x + barScroll;
    for (int i = 0; i < keyBarCount(); ++i)
        if (bx >= keyPos[i].x - 1 && bx < keyPos[i].x + keyPos[i].w + 2) return i;
    return -1;
}

void waitClickRelease() {
    while (Input::clickHeld()) delay(10);
    delay(30);
    Input::discardTrackball();
}

// --- input ---------------------------------------------------------------------------------

TermView::Result handleKeyboard() {
    const char c = Input::readKey();
    if (!c) return TermView::Result::Running;
    if (sessionEnded) return TermView::Result::Exit;
    if (c == 0x0D || c == 0x0A) send(encodeKey(TermKey::Enter, false, altOn));
    else if (c == 0x08) send(encodeKey(TermKey::Backspace, false, altOn));
    else send(encodeChar(c, ctrlOn, altOn));
    clearModifiers();
    return TermView::Result::Running;
}

TermView::Result handleTrackball() {
    int dx, dy;
    Input::takeTrackball(dx, dy);
    accX += dx;
    accY += dy;
    while (abs(accX) >= TB_STEP || abs(accY) >= TB_STEP) {
        const bool vertical = abs(accY) >= abs(accX);
        const int dir = vertical ? (accY > 0 ? 1 : -1) : (accX > 0 ? 1 : -1);
        if (vertical) accY -= dir * TB_STEP;
        else accX -= dir * TB_STEP;
        if (sessionEnded) continue;
        if (barMode) {
            if (vertical) {
                barMode = false;
            } else {
                barSel = constrain(barSel + dir, 0, keyBarCount() - 1);
                ensureSelVisible();
            }
            barDirty = true;
        } else if (Store::settings().trackballArrows) {
            const TermKey k = vertical ? (dir > 0 ? TermKey::Down : TermKey::Up) : (dir > 0 ? TermKey::Right : TermKey::Left);
            send(encodeKey(k, term->appCursorKeys(), altOn));
        } else if (vertical) {
            term->scrollView(-dir * 2);
        }
    }

    // click: short = key bar (select / send), long = session menu
    if (Input::clickHeld()) {
        if (!clickDown) {
            clickDown = true;
            clickStart = millis();
        } else if (millis() - clickStart >= LONG_PRESS_MS) {
            clickDown = false;
            waitClickRelease();
            if (sessionEnded) return TermView::Result::Exit;
            barMode = false;
            barDirty = true;
            return TermView::Result::Menu;
        }
    } else if (clickDown) {
        clickDown = false;
        if (sessionEnded) return TermView::Result::Exit;
        if (term->viewOffset() > 0) {
            term->scrollToBottom();
        } else if (barMode) {
            barMode = false;
            barDirty = true;
            return activateKey(barSel);
        } else {
            barMode = true;
            ensureSelVisible();
            barDirty = true;
        }
    }
    return TermView::Result::Running;
}

TermView::Result handleTouch() {
    int16_t x, y;
    const bool down = Input::readTouch(x, y);
    if (down && !touchDown) {
        touchDown = true;
        touchMoved = false;
        touchStartX = x;
        touchStartY = touchLastY = y;
        touchStartScroll = barScroll;
        touchInBar = y >= SCREEN_H - KEYBAR_H - 4;
    } else if (down && touchDown) {
        if (abs(x - touchStartX) > 8 || abs(y - touchStartY) > 8) touchMoved = true;
        if (touchMoved && touchInBar && barNote.empty()) {
            const int maxScroll = barWidth > SCREEN_W ? barWidth - SCREEN_W : 0;
            const int s = constrain(touchStartScroll - (x - touchStartX), 0, maxScroll);
            if (s != barScroll) {
                barScroll = s;
                barDirty = true;
            }
        } else if (touchMoved && !touchInBar) {
            const int lines = (y - touchLastY) / termFont->height;  // drag down = older lines
            if (lines != 0) {
                term->scrollView(lines);
                touchLastY += lines * termFont->height;
            }
        }
    } else if (!down && touchDown) {
        touchDown = false;
        if (touchMoved) return TermView::Result::Running;
        if (sessionEnded) return TermView::Result::Exit;
        if (term->viewOffset() > 0) {
            term->scrollToBottom();
        } else if (touchInBar) {
            const int i = barHit(touchStartX);
            if (i >= 0) {
                barMode = false;
                barDirty = true;
                return activateKey(i);
            }
        }
    }
    return TermView::Result::Running;
}

void render(bool force) {
    const int cx = term->cursorX(), cy = term->cursorY();
    const bool shown = term->cursorVisible();
    if (cx != curX || cy != curY || shown != curShown) {
        if (curY >= 0 && curY < termRows) term->invalidateRow(curY);
        term->invalidateRow(cy);
        curX = cx;
        curY = cy;
        curShown = shown;
    }
    if (!force && millis() - lastRender < 25) return;
    for (int y = 0; y < termRows; ++y)
        if (term->rowDirty(y)) drawRow(y);
    term->clearDirty();
    lastRender = millis();
}
}  // namespace

namespace TermView {
void begin() {
    lineBuf = static_cast<uint16_t*>(heap_caps_malloc(SCREEN_W * kTermFontMaxHeight * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    barSprite = new TFT_eSprite(&Display::tft());
    barSprite->setColorDepth(16);
    barSprite->createSprite(SCREEN_W, KEYBAR_H);
    termFont = &kTermFonts[Store::settings().font];
    termCols = SCREEN_W / termFont->width;
    termRows = (SCREEN_H - KEYBAR_H) / termFont->height;
    term = new Terminal(termCols, termRows, SCROLLBACK);
    layoutBar();
}

int cols() { return termCols; }
int rows() { return termRows; }

void open(SshClient* client, const std::string& title, const std::string& password) {
    ssh = client;
    sessionTitle = title;
    sessionPassword = password;
    sessionEnded = false;
    barMode = false;
    ctrlOn = altOn = false;
    barNote.clear();
    barScroll = 0;
    accX = accY = 0;
    clickDown = Input::clickHeld();
    touchDown = false;
    setFont(Store::settings().font);
    term->reset();
    Input::discardTrackball();
}

void setFont(int index) {
    index = constrain(index, 0, kTermFontCount - 1);
    termFont = &kTermFonts[index];
    termCols = SCREEN_W / termFont->width;
    termRows = (SCREEN_H - KEYBAR_H) / termFont->height;
    term->resize(termCols, termRows);
    if (ssh && ssh->state() == SshClient::State::Open) ssh->resize(termCols, termRows);
}

void redraw() {
    TFT_eSPI& tft = Display::tft();
    tft.fillScreen(TFT_BLACK);
    curX = curY = -1;
    term->markAllDirty();
    barDirty = true;
    render(true);
    drawBar();
}

void sendPassword() {
    if (!sessionPassword.empty()) send(sessionPassword);
}

void sendText(const std::string& s) { send(s); }

bool ended() { return sessionEnded; }

void snapshot(uint16_t* out) {
    const int w = SCREEN_W;
    for (int i = 0; i < w * SCREEN_H; ++i) out[i] = 0;
    const int stride = termCols * termFont->width;
    for (int y = 0; y < termRows; ++y) {
        renderTermRow(*term, y, *termFont, lineBuf, stride);
        for (int py = 0; py < termFont->height; ++py)
            memcpy(out + (y * termFont->height + py) * w, lineBuf + py * stride, stride * sizeof(uint16_t));
    }
    // the sprite keeps its pixels byte-swapped
    const uint16_t* bar = static_cast<const uint16_t*>(barSprite->getPointer());
    for (int i = 0; i < w * KEYBAR_H; ++i) {
        const uint16_t c = bar[i];
        out[(SCREEN_H - KEYBAR_H) * w + i] = static_cast<uint16_t>((c >> 8) | (c << 8));
    }
}

void openDemo(int variant) {
    open(nullptr, "demo", "");
    term->write(demoContent(variant, termCols, termRows));
}

Result loop() {
    // remote output (limit the time per round so input stays responsive)
    if (ssh) {
        uint8_t buf[1024];
        const uint32_t start = millis();
        size_t n;
        while (millis() - start < 30 && (n = ssh->read(buf, sizeof(buf))) > 0) term->write(buf, n);
        const std::string resp = term->takeResponse();
        if (!resp.empty()) ssh->write(resp);
        if (!sessionEnded && !ssh->busy() &&
            (ssh->state() == SshClient::State::Closed || ssh->state() == SshClient::State::Failed)) {
            while ((n = ssh->read(buf, sizeof(buf))) > 0) term->write(buf, n);
            sessionEnded = true;
            term->scrollToBottom();
            term->write("\r\n\x1b[0;33m[" + ssh->message() + "]\x1b[0m\r\n");
        }
    }

    Result r = handleKeyboard();
    if (r == Result::Running) r = handleTrackball();
    if (r == Result::Running) r = handleTouch();

    render(false);
    updateBarNote();
    if (barDirty) drawBar();
    if (r == Result::Running && !term->anyDirty()) delay(2);
    return r;
}
}  // namespace TermView
