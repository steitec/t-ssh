# Changelog

Changes of t-SSH, the SSH terminal for the LilyGO T-Deck. Releases are git tags `vMAJOR.MINOR.PATCH` with an app image
for a [T-Boot](https://github.com/steitec/t-boot) slot; the build takes the version from `git describe`.

## Unreleased

- With the [T-Keyboard firmware](https://github.com/steitec/t-keyboard) on the keyboard controller: the keyboard is lit at the level chosen in
  T-Boot's settings, and after T-Boot's *Sleep after* time without input the display and keyboard light go off
  (standalone: Medium and 5 min). Only a trackball click wakes the T-Deck;
  keys, rolling and touch are ignored while asleep and nothing reaches the SSH session; an open session keeps running while asleep. ALT+B still switches the
  light until the next wake.
- The keyboard is switched back to character mode at start, since t-64 may have left it in event mode.
- With the original keyboard firmware nothing changes.
- TBootApi 0.2.0 from T-Boot.

## 0.1.1 – 2026-12-05

- Fix: holding the trackball click on a connection opened its menu and then pressed *Connect* in it while the click
  was still held. A screen change now ignores the held click / touch until it is released.
- USB tools: screenshots and remote control over the serial port (`scripts/tssh_serial.py`), demo data for
  screenshots.
- Wiki with screenshots: https://github.com/steitec/t-ssh/wiki

## 0.1.0 – 2026-12-05

- First version: connection list with favorites, quick connect, connection editor, password and key login
  (keys from `/ssh/` on the SD card), host key check (trust on first use).
- Terminal: xterm-256color emulation, 6 font sizes (5x8 to 10x20), 1000 lines of history, special key bar with sticky Ctrl/Alt,
  trackball as arrow keys, session menu.
- Runs under T-Boot (uses its WiFi network, data in the slot's folder) or standalone.
