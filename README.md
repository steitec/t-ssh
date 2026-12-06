# t-SSH – SSH terminal for the LilyGO T-Deck

[![Release](https://img.shields.io/github/v/release/steitec/t-ssh?sort=semver)](https://github.com/steitec/t-ssh/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/steitec/t-ssh/total)](https://github.com/steitec/t-ssh/releases)
[![License](https://img.shields.io/github/license/steitec/t-ssh)](LICENSE)
[![Hardware](https://img.shields.io/badge/hardware-LilyGO%20T--Deck%20%2F%20Plus-blue)](https://lilygo.cc/products/t-deck)
[![ESP32-S3](https://img.shields.io/badge/chip-ESP32--S3-orange)](https://www.espressif.com/en/products/socs/esp32-s3)
[![T-Boot catalog](https://img.shields.io/badge/T--Boot-in%20catalog-teal)](https://github.com/steitec/t-boot-catalog)
[![Wiki](https://img.shields.io/badge/docs-wiki-informational)](https://github.com/steitec/t-ssh/wiki)

**t-SSH** is an SSH client for the **LilyGO T-Deck** and **T-Deck Plus**, in the spirit of the Android app JuiceSSH:
a list of saved connections with **favorites**, quick connect, and a **row of special keys** under the terminal
(Esc, Ctrl, Alt, Tab, arrows, `| ~ / \ { } [ ] < > $ &` …, F1–F12). It runs as a slot of
**[T-Boot](https://github.com/steitec/t-boot)**, the dual-boot launcher for the T-Deck, or standalone.

<p>
<img src="https://raw.githubusercontent.com/wiki/steitec/t-ssh/images/list.png" alt="Connection list with favorites" width="320">
<img src="https://raw.githubusercontent.com/wiki/steitec/t-ssh/images/term-htop.png" alt="htop in the terminal" width="320">
</p>
<p>
<img src="https://raw.githubusercontent.com/wiki/steitec/t-ssh/images/term-bar.png" alt="Special key bar" width="320">
<img src="https://raw.githubusercontent.com/wiki/steitec/t-ssh/images/hostkey.png" alt="Host key check" width="320">
</p>

**Documentation with more screenshots: [Wiki](https://github.com/steitec/t-ssh/wiki)** · [Changelog](CHANGELOG.md)

## Install with T-Boot

1. Build (see below) or take `t-ssh-vX.Y.Z-app.bin` from a release.
2. Copy the `.bin` to the SD card and install it in T-Boot: **SD** → file → slot.
   Over USB instead (slot 1 / slot 2):
   ```bash
   esptool.py --chip esp32s3 write_flash 0x1A0000 .pio/build/t-deck/firmware.bin   # slot 2: 0x6A0000
   ```
3. Start t-SSH from the T-Boot dashboard. It uses **T-Boot's WiFi network** automatically; another network can be
   set up under **WiFi**.

The image is a plain ESP32-S3 app (ESP-IDF 4.4.7, like T-Boot), about 1.5 MB, and fits a 5 MB slot. Its app descriptor
says `t-SSH <version>`, so T-Boot shows the right name.

## Use

**Connections** (home screen)

| Action | How |
|---|---|
| Connect | tap / trackball click on a connection |
| Menu (edit, favorite, duplicate, delete) | long press / hold the trackball click |
| New connection | **+ New**: nickname, host, port, user, password (or empty = ask), key file, favorite |
| Quick connect | **Quick**: `user@host:port`, optionally saved |
| Favorites | shown on top (amber badge); the rest sorted by last use |

On the first connection to a host t-SSH shows the host key fingerprint (SHA256) and asks whether to trust it. Trusted
keys are kept; a **changed key** gives a red warning.

**Terminal**

| Input | Effect |
|---|---|
| Keyboard | typed into the session (Enter, Backspace = DEL, Alt + key = the printed symbols) |
| Key bar | tap a key; swipe the bar sideways for more keys. **Ctrl** / **Alt** stay on for the next key (Ctrl, then `c` = Ctrl+C) |
| Trackball roll | arrow keys (or scroll the history, see Settings) |
| Trackball click | select a key in the bar with the trackball, click again sends it; roll up/down leaves the bar |
| Hold trackball click | session menu: font size, send password, Ctrl+C, disconnect, back to T-Boot |
| Swipe on the terminal | scroll back through the history (1000 lines); tap or type to return |

Six font sizes (X11 misc-fixed), from 5x8 pixels (64x27 characters) over 6x10 (53x21), 7x13 (45x16), 8x13 (40x16)
and 9x15 (35x14) to 10x20 (32x10). Change it in Settings or during a session in the session menu; the size of the
remote terminal follows.

**Private keys:** put them into `/ssh/` on the SD card (OpenSSH or PEM format, e.g. `id_ed25519`), then pick the file
in the connection's settings. If the key has a passphrase, put it into the password field.

## Terminal emulation

`xterm-256color`: UTF-8, 256 colours (24-bit colours are mapped to the nearest), bold/underline/reverse, scroll
regions, alternate screen (vim, less, htop, mc), application cursor keys, DEC line drawing, box drawing and block
characters, wide characters (shown as `?` in two cells), window title, cursor position reports.

## What does not work (yet)

- Tested on a T-Deck under T-Boot (slot 2): start, connection list, T-Boot's WiFi, password login to a
  host on the LAN (`.local` name). Not yet tested: key login, full-screen programs (vim, htop, mc), standalone mode.
- No mouse reporting, no SFTP/SCP, no port forwarding, no SSH agent.
- Passwords are stored **unencrypted** in the flash of the T-Deck (leave the field empty to be asked each time).
- Characters outside Latin-1, box drawing and blocks are shown as `?`.
- Key generation on the device: not yet (create the key on a PC and copy it to `/ssh/`).

## Build

```bash
pio run                 # firmware: .pio/build/t-deck/firmware.bin
pio test -e native      # host tests: terminal emulator, keys, host list
scripts/make_release.sh v0.1.0   # release-v0.1.0/t-ssh-v0.1.0-app.bin + SHA256SUMS
```

Same platform as T-Boot: PlatformIO, espressif32 6.9.0 (Arduino core 2.0.17 / ESP-IDF 4.4.7), LVGL 9.2, TFT_eSPI,
ArduinoJson 7, [LibSSH-ESP32](https://github.com/ewpa/LibSSH-ESP32) 5.10.

`pio run -t upload` flashes **standalone** (own partition table `partitions_standalone.csv`). This replaces T-Boot and
its slots.

## Layout

```
src/core/      hardware-free logic with host tests: Terminal (VT100/xterm), KeyEncoder, KeyBar, HostList, fonts
src/term/      TermView: draws the terminal + key bar directly to the TFT, terminal input
src/ssh/       SshClient: libssh session in its own FreeRTOS task
src/ui/        LVGL screens (connections, editor, quick connect, connect/host key/password, WiFi, settings)
src/storage/   hosts.json + known_hosts on LittleFS, settings in NVS, keys from the SD card
src/net/       WiFi (own network or T-Boot's)
src/hw/        display (ST7789 + LVGL), keyboard, trackball, touch
lib/TBootApi/  copy of T-Boot's API header (MIT)
src/DebugConsole.*  serial commands: screenshots, remote control (scripts/tssh_serial.py)
scripts/       version, app descriptor, font generator, release, serial tool
```

Screenshot over USB while t-SSH runs: `~/.platformio/penv/bin/python scripts/tssh_serial.py shot out.png`
(more in the wiki: USB tools).

### Data under T-Boot

- `hosts.json` and `known_hosts` in the slot's folder on T-Boot's `storage` LittleFS (`/slotN`), so they stay when
  you switch slots. T-Boot's "clear data" for the slot deletes them.
- Settings (font, trackball, own WiFi) in the slot's NVS namespace `nvs_slotN`.
- T-Boot's WiFi credentials (`tboot_wifi`) are only read.

## License

MIT, see [LICENSE](LICENSE). The fonts in `src/core/TermFonts.cpp` are generated from the X11 misc-fixed fonts
(public domain). The firmware links [LibSSH-ESP32](https://github.com/ewpa/LibSSH-ESP32) (libssh, LGPL-2.1); LVGL,
TFT_eSPI and ArduinoJson are MIT/FreeBSD licensed and fetched by PlatformIO.
