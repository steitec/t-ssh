// Copied from T-Boot (https://github.com/steitec/t-boot), MIT license.
#pragma once
// TBootKbLight - talks to the T-Keyboard firmware on the T-Deck's keyboard controller (Arduino Wire).
// Call tbootKbDetect() once at start; send nothing else if it returns false (original firmware).
// Every command is a write of its own ending with STOP (T-Keyboard needs it before the next read).

#include <Arduino.h>
#include <Wire.h>

#include "TBootKeyboard.h"

static inline void tbootKbCommand(TwoWire& wire, uint8_t cmd, int arg = -1) {
    wire.beginTransmission(TBOOT_KB_ADDR);
    wire.write(cmd);
    if (arg >= 0) wire.write(static_cast<uint8_t>(arg));
    wire.endTransmission(true);
}

// True if the keyboard runs the T-Keyboard firmware (version query 0x08 -> 0xC3 <version>).
// Retries while the controller does not acknowledge yet (it needs a moment after power-on).
static inline bool tbootKbDetect(TwoWire& wire, uint32_t timeoutMs = 1000) {
    const uint32_t start = millis();
    while (true) {
        wire.beginTransmission(TBOOT_KB_ADDR);
        wire.write(0x08);
        if (wire.endTransmission(true) == 0) break;
        if (millis() - start >= timeoutMs) return false;
        delay(50);
    }
    if (wire.requestFrom(static_cast<uint8_t>(TBOOT_KB_ADDR), static_cast<uint8_t>(2)) != 2) return false;
    const uint8_t b0 = wire.read();
    const uint8_t b1 = wire.read();
    return tbootIsTKeyboardReply(b0, b1);
}

// Standard (character) mode, 0x04. A slot may have left the keyboard in event mode (0x07), e.g.
// t-64 before "Back to T-Boot": programs that read characters switch back after tbootKbDetect().
static inline void tbootKbKeyMode(TwoWire& wire) { tbootKbCommand(wire, 0x04); }

// Keyboard light at `duty` (0 = off). Also sets the ALT+B brightness, so ALT+B toggles to the same level.
static inline void tbootKbLightWrite(TwoWire& wire, uint8_t duty) {
    if (duty > 30) tbootKbCommand(wire, 0x02, duty);
    tbootKbCommand(wire, 0x01, duty);
}

// Light off for sleep (0x05); the keyboard remembers the brightness for tbootKbWake() (0x06).
static inline void tbootKbSleep(TwoWire& wire) { tbootKbCommand(wire, 0x05); }
static inline void tbootKbWake(TwoWire& wire) { tbootKbCommand(wire, 0x06); }
