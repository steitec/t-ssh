#pragma once
#include <lvgl.h>
#include <stdint.h>

// Keyboard (ESP32-C3 on I2C 0x55), trackball (pulses + click) and GT911 touch.
// The LVGL input devices read from here; the terminal uses the raw functions.
namespace Input {
void begin();
void attachLvgl();
lv_group_t* group();          // the keypad's focus group (screens add their widgets)
void resetGroup();            // empty group for a new screen
// After a screen change: ignore the trackball click / touch that is still held, so it does not
// press a widget of the new screen.
void blockUntilReleased();

// raw access (terminal mode)
char readKey();               // next key from the keyboard, 0 = none (polled at most every 15 ms)
void takeTrackball(int& dx, int& dy);  // accumulated pulses since the last call
void discardTrackball();
bool clickHeld();             // trackball button currently pressed
bool readTouch(int16_t& x, int16_t& y);  // true while touched (screen coordinates)
uint32_t lastActivityMs();

// Sleep (see PowerSave): while asleep, keys, trackball rolling, click and touch are swallowed
// (readKey() returns 0, takeTrackball() 0/0, clickHeld()/readTouch() false, LVGL gets nothing);
// only a trackball click sets the wake flag. That click, a touch begun while asleep and any rolling
// until the trackball is quiet after the click are ignored.
void setAsleep(bool asleep);
bool takeWakeInput();  // returns and clears the wake flag
void pollWake();       // reads all inputs once (while asleep, when nothing else polls them)

// Serial console (screenshots / remote control): fake input as if typed or rolled.
void injectKeys(const char* s);          // characters as from the keyboard (0x0D = Enter, 0x08 = Backspace)
void injectTrackball(int dx, int dy);    // pulses
void injectClick(uint32_t ms);           // trackball button held for ms
}
