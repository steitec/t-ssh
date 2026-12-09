// t-SSH – SSH terminal for the LilyGO T-Deck / T-Deck Plus (runs as a T-Boot slot or standalone)
#include <Arduino.h>

#include "App.h"
#include "config.h"
#include "hw/Display.h"
#include "hw/Input.h"
#include "hw/PowerSave.h"
#include "net/Wifi.h"
#include "storage/Store.h"
#include "term/TermView.h"
#include "ui/Ui.h"

void setup() {
    Serial.begin(115200);
    pinMode(PIN_POWER_ON, OUTPUT);
    digitalWrite(PIN_POWER_ON, HIGH);  // keyboard, touch, ...
    analogReadResolution(12);
    delay(100);                        // let the keyboard controller start

    Display::begin();
    Input::begin();
    Input::attachLvgl();
    PowerSave::begin();
    Store::begin();
    Wifi::begin();
    Ui::begin();
    TermView::begin();
    App::begin();
    Ui::showHostList();
    Serial.printf("%s %s ready, data in %s\n", APP_NAME, TSSH_VERSION, Store::dataDir().c_str());
}

void loop() { App::loop(); }
