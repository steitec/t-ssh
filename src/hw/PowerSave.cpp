#include "PowerSave.h"

#include <Arduino.h>
#include <TBootApi.h>
#include <TBootKbLight.h>
#include <Wire.h>

#include "Display.h"
#include "Input.h"

// All keyboard writes happen in the main loop, the same task that polls the keyboard.
namespace {
bool detected = false;
bool sleeping = false;
uint8_t duty = 0;
uint8_t sleepMin = 0;
}  // namespace

namespace PowerSave {
void begin() {
    detected = tbootKbDetect(Wire);
    Serial.printf("keyboard: %s\n", detected ? "T-Keyboard firmware" : "original firmware");
    if (!detected) return;
    duty = tbootKbLightDuty(tbootKbLightLevel());
    sleepMin = tbootSleepMinutes();
    tbootKbKeyMode(Wire);  // t-64 may have left it in event mode
    tbootKbWake(Wire);
    tbootKbLightWrite(Wire, duty);
}

void loop() {
    if (!detected) return;
    if (sleeping) {
        Input::pollWake();
        if (!Input::takeWakeInput()) return;
        sleeping = false;
        Input::setAsleep(false);
        Display::setBacklight(true);
        tbootKbWake(Wire);
        tbootKbLightWrite(Wire, duty);
        return;
    }
    if (!tbootSleepDue(millis(), Input::lastActivityMs(), sleepMin)) return;
    sleeping = true;
    Input::setAsleep(true);
    tbootKbSleep(Wire);
    Display::setBacklight(false);
}

bool asleep() { return sleeping; }
}  // namespace PowerSave
