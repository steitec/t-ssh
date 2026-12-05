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
}
