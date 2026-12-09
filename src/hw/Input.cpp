#include "Input.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"
#include <TBootKeyboard.h>

namespace {
lv_indev_t* touchIndev = nullptr;
lv_indev_t* keyIndev = nullptr;
lv_group_t* grp = nullptr;
uint8_t touchAddr = 0;
uint32_t lastActivity = 0;
bool blockClick = false;
char injected[128];
uint8_t injHead = 0, injTail = 0;
volatile uint32_t clickUntil = 0;

bool clickPin() { return digitalRead(PIN_TB_PRESS) == LOW || static_cast<int32_t>(clickUntil - millis()) > 0; }
bool blockTouch = false;

// Sleep (PowerSave): only a trackball click wakes the T-Deck; keys, rolling and touch are
// swallowed while asleep. Nothing of it reaches LVGL or the terminal.
bool asleep = false;
bool wakeInput = false;
bool sleepBlockClick = false;  // the click that woke: ignored until released
bool sleepBlockTouch = false;  // a touch while asleep: ignored until released
void noteWake() {
    wakeInput = true;
    lastActivity = millis();
}

bool tbSettling = false;       // after the waking click: drop rolling until the trackball is quiet
uint32_t tbLastPulse = 0;

// true if trackball pulses must be dropped: asleep (rolling does not wake), while the waking click
// is held, and until the trackball is quiet after it
bool dropTrackball(bool anyPulse) {
    if (asleep) return true;
    if (!tbSettling) return false;
    if (sleepBlockClick) {
        tbLastPulse = millis();
        return true;
    }
    if (anyPulse) {
        tbLastPulse = millis();
        return true;
    }
    if (!tbootTrackballSettled(millis(), tbLastPulse)) return true;
    tbSettling = false;
    return false;
}

volatile int16_t tbUp = 0, tbDown = 0, tbLeft = 0, tbRight = 0;
void IRAM_ATTR isrUp() { tbUp++; }
void IRAM_ATTR isrDown() { tbDown++; }
void IRAM_ATTR isrLeft() { tbLeft++; }
void IRAM_ATTR isrRight() { tbRight++; }

// keys for LVGL
uint32_t keyQueue[16];
uint8_t qHead = 0, qTail = 0;
void pushKey(uint32_t k) {
    const uint8_t next = (qHead + 1) % 16;
    if (next == qTail) return;
    keyQueue[qHead] = k;
    qHead = next;
}
bool popKey(uint32_t& k) {
    if (qHead == qTail) return false;
    k = keyQueue[qTail];
    qTail = (qTail + 1) % 16;
    return true;
}

uint32_t mapKey(char c) {
    switch (c) {
        case 0x0D:
        case 0x0A: return LV_KEY_ENTER;
        case 0x08: return LV_KEY_BACKSPACE;
        case 0x1B: return LV_KEY_ESC;
        default: return static_cast<uint8_t>(c);
    }
}

void pollForLvgl() {
    const char c = Input::readKey();
    if (c) pushKey(mapKey(c));
    noInterrupts();
    const int u = tbUp, d = tbDown, l = tbLeft, r = tbRight;
    interrupts();
    if (dropTrackball(u || d || l || r)) {  // asleep, or a roll around the waking click
        Input::discardTrackball();
        return;
    }
    if (u >= TB_STEP || l >= TB_STEP) pushKey(LV_KEY_PREV);
    else if (d >= TB_STEP || r >= TB_STEP) pushKey(LV_KEY_NEXT);
    else return;
    Input::discardTrackball();
    lastActivity = millis();
}

void keypadRead(lv_indev_t*, lv_indev_data_t* data) {
    static bool pressed = false;
    static uint32_t lastKey = 0;
    if (blockClick) {
        if (Input::clickHeld()) {
            data->key = LV_KEY_ENTER;
            data->state = LV_INDEV_STATE_RELEASED;
            pressed = false;
            return;
        }
        blockClick = false;
    }
    // trackball click is a real button: report it as held ENTER (long press works)
    if (Input::clickHeld()) {
        data->key = LV_KEY_ENTER;
        data->state = LV_INDEV_STATE_PRESSED;
        lastKey = LV_KEY_ENTER;
        pressed = true;
        lastActivity = millis();
        return;
    }
    if (pressed) {
        data->key = lastKey;
        data->state = LV_INDEV_STATE_RELEASED;
        pressed = false;
        data->continue_reading = qHead != qTail;
        return;
    }
    pollForLvgl();
    uint32_t k;
    if (popKey(k)) {
        data->key = k;
        data->state = LV_INDEV_STATE_PRESSED;
        lastKey = k;
        pressed = true;
        data->continue_reading = true;
    } else {
        data->key = lastKey;
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

bool gtRead(uint16_t reg, uint8_t* buf, uint8_t len) {
    Wire.beginTransmission(touchAddr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(touchAddr, len) != len) return false;
    for (uint8_t i = 0; i < len; ++i) buf[i] = Wire.read();
    return true;
}

void gtWrite(uint16_t reg, uint8_t val) {
    Wire.beginTransmission(touchAddr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    Wire.write(val);
    Wire.endTransmission();
}

bool probe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

void touchRead(lv_indev_t*, lv_indev_data_t* data) {
    static int16_t lx = 0, ly = 0;
    int16_t x, y;
    const bool down = Input::readTouch(x, y);
    if (blockTouch && down) {
        data->state = LV_INDEV_STATE_RELEASED;
        data->point.x = lx;
        data->point.y = ly;
        return;
    }
    blockTouch = false;
    if (down) {
        lx = x;
        ly = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
    data->point.x = lx;
    data->point.y = ly;
}
}  // namespace

namespace Input {
void begin() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
    pinMode(PIN_TB_PRESS, INPUT_PULLUP);
    pinMode(PIN_TB_UP, INPUT_PULLUP);
    pinMode(PIN_TB_DOWN, INPUT_PULLUP);
    pinMode(PIN_TB_LEFT, INPUT_PULLUP);
    pinMode(PIN_TB_RIGHT, INPUT_PULLUP);
    attachInterrupt(PIN_TB_UP, isrUp, FALLING);
    attachInterrupt(PIN_TB_DOWN, isrDown, FALLING);
    attachInterrupt(PIN_TB_LEFT, isrLeft, FALLING);
    attachInterrupt(PIN_TB_RIGHT, isrRight, FALLING);
    if (probe(TOUCH_I2C_ADDR)) touchAddr = TOUCH_I2C_ADDR;
    else if (probe(TOUCH_I2C_ADDR_2)) touchAddr = TOUCH_I2C_ADDR_2;
    lastActivity = millis();
}

void attachLvgl() {
    grp = lv_group_create();
    lv_group_set_default(grp);
    touchIndev = lv_indev_create();
    lv_indev_set_type(touchIndev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touchIndev, touchRead);
    keyIndev = lv_indev_create();
    lv_indev_set_type(keyIndev, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(keyIndev, keypadRead);
    lv_indev_set_group(keyIndev, grp);
}

lv_group_t* group() { return grp; }

void blockUntilReleased() {
    // LVGL would otherwise process the release (CLICKED) on the newly focused widget
    if (keyIndev) lv_indev_wait_release(keyIndev);
    if (touchIndev) lv_indev_wait_release(touchIndev);
    blockClick = clickPin();
    blockTouch = true;  // cleared by the next read without touch
}

void resetGroup() {
    lv_group_remove_all_objs(grp);
    lv_group_set_editing(grp, false);
}

char readKey() {
    if (injHead != injTail) {
        const char c = injected[injTail];
        injTail = (injTail + 1) % sizeof(injected);
        lastActivity = millis();
        return c;
    }
    static uint32_t last = 0;
    if (millis() - last < 15) return 0;
    last = millis();
    if (Wire.requestFrom(static_cast<uint8_t>(KB_I2C_ADDR), static_cast<uint8_t>(1)) != 1) return 0;
    const char c = static_cast<char>(Wire.read());
    if (c) lastActivity = millis();
    if (asleep) return 0;  // keys do not wake and are not typed
    return c;
}

void takeTrackball(int& dx, int& dy) {
    noInterrupts();
    dx = tbRight - tbLeft;
    dy = tbDown - tbUp;
    tbUp = tbDown = tbLeft = tbRight = 0;
    interrupts();
    if (dx || dy) lastActivity = millis();
    if (dropTrackball(dx || dy)) dx = dy = 0;
}

void discardTrackball() {
    noInterrupts();
    tbUp = tbDown = tbLeft = tbRight = 0;
    interrupts();
}

bool clickHeld() {
    const bool p = clickPin();
    if (p && asleep) {  // the only input that wakes
        noteWake();
        sleepBlockClick = true;
        tbSettling = true;  // a roll while clicking must not reach the terminal or LVGL
        tbLastPulse = millis();
    }
    if (sleepBlockClick) {
        if (!p) sleepBlockClick = false;
        return false;
    }
    return p;
}

bool rawReadTouch(int16_t& x, int16_t& y) {
    static bool down = false;
    static int16_t lx = 0, ly = 0;
    static uint32_t lastPoll = 0;
    if (!touchAddr) return false;
    if (millis() - lastPoll < 10) {
        x = lx;
        y = ly;
        return down;
    }
    lastPoll = millis();
    uint8_t status = 0;
    if (!gtRead(0x814E, &status, 1)) return down = false;
    if (!(status & 0x80)) {  // no new data: keep the last state
        x = lx;
        y = ly;
        return down;
    }
    down = false;
    if ((status & 0x0F) > 0) {
        uint8_t p[4];
        if (gtRead(0x8150, p, 4)) {
            const int16_t rx = p[0] | (p[1] << 8);
            const int16_t ry = p[2] | (p[3] << 8);
            // portrait -> landscape (swap x/y, invert y), as in T-Boot
            lx = constrain(ry, 0, SCREEN_W - 1);
            ly = constrain(TOUCH_RAW_W - 1 - rx, 0, SCREEN_H - 1);
            down = true;
            lastActivity = millis();
        }
    }
    gtWrite(0x814E, 0);
    x = lx;
    y = ly;
    return down;
}

bool readTouch(int16_t& x, int16_t& y) {
    const bool d = rawReadTouch(x, y);
    if (d && asleep) sleepBlockTouch = true;  // touch does not wake; ignored until released
    if (sleepBlockTouch) {
        if (!d) sleepBlockTouch = false;
        return false;
    }
    return d;
}

uint32_t lastActivityMs() { return lastActivity; }

void setAsleep(bool on) {
    asleep = on;
    if (on) wakeInput = false;
}

bool takeWakeInput() {
    const bool w = wakeInput;
    wakeInput = false;
    return w;
}

void pollWake() {
    if (wakeInput) return;
    readKey();
    int dx, dy;
    takeTrackball(dx, dy);
    clickHeld();
    int16_t x, y;
    readTouch(x, y);
}

void injectKeys(const char* s) {
    for (; *s; ++s) {
        const uint8_t next = (injHead + 1) % sizeof(injected);
        if (next == injTail) break;
        injected[injHead] = *s;
        injHead = next;
    }
}

void injectTrackball(int dx, int dy) {
    noInterrupts();
    if (dx > 0) tbRight += dx; else tbLeft -= dx;
    if (dy > 0) tbDown += dy; else tbUp -= dy;
    interrupts();
}

void injectClick(uint32_t ms) { clickUntil = millis() + ms; }
}  // namespace Input
