#include "Wifi.h"

#include <Preferences.h>
#include <WiFi.h>

#include "storage/Store.h"

namespace {
String currentSsid;
bool fromTBoot = false;

void beginWith(const String& s, const String& p) {
    currentSsid = s;
    WiFi.disconnect();
    if (!s.isEmpty()) WiFi.begin(s.c_str(), p.c_str());
}
}  // namespace

namespace Wifi {
void begin() {
    WiFi.mode(WIFI_STA);
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.setHostname("t-ssh");
    AppSettings& s = Store::settings();
    if (!s.wifiSsid.isEmpty()) {
        fromTBoot = false;
        beginWith(s.wifiSsid, s.wifiPass);
        return;
    }
    Preferences p;  // T-Boot keeps its WiFi in the system NVS; read only
    if (p.begin("tboot_wifi", true)) {
        const String ssid = p.getString("ssid", "");
        const String pass = p.getString("pass", "");
        p.end();
        fromTBoot = !ssid.isEmpty();
        beginWith(ssid, pass);
    }
}

bool connected() { return WiFi.status() == WL_CONNECTED; }
String ssid() { return connected() ? WiFi.SSID() : currentSsid; }
String ip() { return WiFi.localIP().toString(); }
int rssi() { return WiFi.RSSI(); }
bool usingTBootCredentials() { return fromTBoot; }

void connect(const String& s, const String& pass) {
    AppSettings& c = Store::settings();
    c.wifiSsid = s;
    c.wifiPass = pass;
    Store::saveSettings();
    fromTBoot = false;
    beginWith(s, pass);
}

void forgetOwn() {
    AppSettings& c = Store::settings();
    c.wifiSsid = "";
    c.wifiPass = "";
    Store::saveSettings();
    begin();
}

void startScan() {
    WiFi.scanDelete();
    WiFi.scanNetworks(true, false);
}

bool scanDone() { return WiFi.scanComplete() >= 0; }

std::vector<WifiNet> scanResults() {
    std::vector<WifiNet> out;
    const int n = WiFi.scanComplete();
    for (int i = 0; i < n; ++i) {
        const String s = WiFi.SSID(i);
        if (s.isEmpty()) continue;
        bool dup = false;
        for (auto& e : out) dup |= e.ssid == s;
        if (!dup) out.push_back({s, WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
    }
    return out;
}
}  // namespace Wifi
