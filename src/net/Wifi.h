#pragma once
#include <Arduino.h>
#include <vector>

struct WifiNet {
    String ssid;
    int32_t rssi;
    bool secure;
};

// Station mode with t-SSH's own credentials or, if there are none, T-Boot's ("tboot_wifi").
namespace Wifi {
void begin();
bool connected();
String ssid();       // configured / connected network
String ip();
int rssi();
bool usingTBootCredentials();
void connect(const String& ssid, const String& pass);  // stores as own credentials
void forgetOwn();    // back to T-Boot's network
void startScan();
bool scanDone();
std::vector<WifiNet> scanResults();
}
