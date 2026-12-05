#pragma once
// The terminal screen: draws the Terminal straight to the TFT (LVGL paused), the special key
// bar at the bottom, and turns keyboard / trackball / touch into bytes for the SSH session.
#include <string>

#include "Terminal.h"
#include "ssh/SshClient.h"

namespace TermView {
enum class Result { Running, Menu, Exit };

void begin();
// Starts a fresh session view (clears the terminal, uses the font from the settings).
void open(SshClient* client, const std::string& title, const std::string& password);
Result loop();
void redraw();               // full repaint, e.g. after the session menu
void setFont(int index);     // 0..2; resizes the terminal and the remote pty
int cols();
int rows();
void sendPassword();         // types the saved password (session menu)
void sendText(const std::string& s);
bool ended();

// Serial console: the whole screen (terminal + key bar) as RGB565, 320x240, native byte order.
void snapshot(uint16_t* out);
// Demo session without SSH (screenshots): 0 shell, 1 htop-like, 2 file manager-like.
void openDemo(int variant);
}
