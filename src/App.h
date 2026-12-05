#pragma once
#include <string>

#include "HostList.h"
#include "ssh/SshClient.h"

// Flow between the LVGL screens and the terminal.
namespace App {
void begin();
void loop();

SshClient& ssh();
// Starts a session (loads the key from the SD card if set). hostId 0 = not saved (quick connect).
// Returns false with an error text if it cannot start.
bool connect(const Host& host, std::string& error);
const Host& currentHost();

void enterTerminal();   // LVGL paused, terminal drawn directly
void resumeTerminal();  // back from the session menu
void endSession();      // disconnect, back to the host list
bool inTerminal();
void enterDemoTerminal(int variant);  // serial console: terminal screenshots without SSH
}
