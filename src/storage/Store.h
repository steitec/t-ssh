#pragma once
#include <Arduino.h>
#include <vector>

#include "HostList.h"

struct AppSettings {
    uint8_t font = 1;            // index into kTermFonts (0 = smallest .. 5 = largest)
    bool trackballArrows = true; // trackball sends arrow keys in the terminal
    String wifiSsid;             // own WiFi; empty -> use T-Boot's
    String wifiPass;
};

// Persistent data: hosts and known host keys on LittleFS, settings in NVS.
namespace Store {
void begin();
bool underTBoot();
String dataDir();            // e.g. "/fs/slot1" (LittleFS) – "" if no filesystem
bool fsReady();

AppSettings& settings();
void saveSettings();

HostList& hosts();
void saveHosts();
// Sample connections for screenshots: replaces the list in memory, nothing is saved until restart.
void loadDemoHosts();

KnownHosts& knownHosts();
void saveKnownHosts();

// SD card: private keys in /ssh
std::vector<String> listKeyFiles();          // full paths
bool readSdFile(const String& path, std::string& out, size_t maxBytes = 16384);
}
