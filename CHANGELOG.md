# Changelog

Changes of t-SSH, the SSH terminal for the LilyGO T-Deck. Releases are git tags `vMAJOR.MINOR.PATCH` with an app image
for a [T-Boot](https://github.com/steitec/t-boot) slot; the build takes the version from `git describe`.

## 0.1.0 – 2026-12-05

- First version: connection list with favorites, quick connect, connection editor, password and key login
  (keys from `/ssh/` on the SD card), host key check (trust on first use).
- Terminal: xterm-256color emulation, 6 font sizes (5x8 to 10x20), 1000 lines of history, special key bar with sticky Ctrl/Alt,
  trackball as arrow keys, session menu.
- Runs under T-Boot (uses its WiFi network, data in the slot's folder) or standalone.
