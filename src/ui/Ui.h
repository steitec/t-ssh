#pragma once
#include <stdint.h>

// LVGL screens. Each show*() builds a fresh full screen (320x240) and focuses its first widget.
namespace Ui {
void begin();               // theme, status timer
void showHostList();        // home: favourites + connections (like JuiceSSH)
void showHostEdit(uint32_t hostId);  // 0 = new connection
void showQuickConnect();
void showWifi();
void showSettings();
void showSessionMenu();     // during a session (long trackball click / "Menu" key)
}
