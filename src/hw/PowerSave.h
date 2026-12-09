#pragma once

// Keyboard light and sleep, only with the T-Keyboard firmware on the keyboard controller.
// With LilyGO's original firmware nothing is sent and t-SSH never sleeps (as before).
//
// The keyboard light level and the sleep time come from T-Boot's settings (defaults: Medium,
// 5 min, also when running standalone). Asleep: display and keyboard light off; an open SSH session
// keeps running. The next key, trackball movement, click or touch wakes and does nothing else.
namespace PowerSave {
void begin();  // after Input::begin(): detects T-Keyboard, character mode, light
void loop();   // call from the main loop, in menus and in the terminal
bool asleep();
}
