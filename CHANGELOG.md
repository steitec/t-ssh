# Changelog

Changes of t-SSH, the SSH terminal for the LilyGO T-Deck. Releases are git tags `vMAJOR.MINOR.PATCH` with an app image
for a [T-Boot](https://github.com/steitec/t-boot) slot; the build takes the version from `git describe`.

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
