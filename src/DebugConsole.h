#pragma once
// Serial commands for screenshots and remote control (115200 baud, one per line):
//   shot                 screen as "SHOT 320 240", 240 lines "D <hex RGB565 big-endian>", "END"
//   key <text>           type text; \n = Enter, \b = Backspace, \e = Esc, \\ = backslash
//   tb <up|down|left|right> [n]   roll the trackball n steps (default 1)
//   click [ms]           trackball click (default 80 ms; 1000 = long press)
//   show <list|edit|quick|wifi|settings|menu>   open a screen
//   demo                 sample connections in memory (not saved) and the list
//   demoterm <0|1|2>     terminal with sample content (shell, htop-like, file manager-like), no SSH
//   font <0..5>          terminal font until restart (not saved)
// scripts/tssh_serial.py speaks this protocol.
namespace DebugConsole {
void poll();
}
