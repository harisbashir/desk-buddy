# Desk Buddy

A touchscreen desk companion built on the ESP32 "Cheap Yellow Display" (ESP32-2432S028, 2.8" 320×240).

- **PC**: rings for CPU and GPU load, temperature and fan speed, plus RAM and VRAM use, from a Windows PC.
- **Apps**: up to six one-tap app launchers for that PC, and below them six PC actions: mic mute, audio output, screenshot, lock, sleep and Wake-on-LAN.
- **Music**: what's playing (Spotify or any Windows media session) with play/pause, next, previous, volume and mute, and a button that opens Spotify (or your default music app).
- **Printers**: live status and full controls for a Klipper/Moonraker printer, and read-only status for a Bambu Lab printer (the PC app reads it from Bambu's cloud and passes it on).
- Pages are modules, so new ones are easy to add.

Plugged into the PC it talks over USB; unplug it and carry it to another room and it carries on over Wi-Fi, then moves back to USB when you plug it in again. A small Windows tray app (the companion) sends PC stats and media info and runs the button actions.

## Install

**1. Flash the board.** Open the [web installer](https://harisbashir.github.io/desk-buddy/) in Chrome or Edge, plug the CYD in with a USB-C data cable, click **Connect & Install** and pick its serial port. Re-installing keeps Wi-Fi and pairing. (Without a browser: `esptool.py --chip esp32 write_flash 0x0 desk-buddy-full.bin` from the [latest release](https://github.com/harisbashir/desk-buddy/releases/latest); this full image also wipes saved settings.)

**2. Join Wi-Fi.** On first boot Desk Buddy shows a Wi-Fi setup screen. Join the `DeskBuddy-Setup` network on your phone; a setup page opens where you pick your home network.

**3. Install the Windows app.** Download `DeskBuddy.exe` from the [latest release](https://github.com/harisbashir/desk-buddy/releases/latest) and run it. Windows SmartScreen may warn about an unrecognised app because it isn't code-signed: choose **More info › Run anyway**. It copies itself to `%LOCALAPPDATA%\DeskBuddy`, adds itself to the Start menu, starts with Windows and lives in the tray. It asks for admin rights each time it starts (choose **Yes**) so it can read CPU temperature and fan speeds; choose **No** and everything else still works.

**4. Pair.** Desk Buddy shows a six-digit code; type it into the window the tray app opens. Done: stats, music and app buttons appear.

**Settings** (double-click the tray icon): app buttons (up to six), your Moonraker address and optional API key, Bambu Lab sign-in (your password is never stored), brightness and dimming, and updates. **Check for Updates** on the Board tab updates both the app and the board's firmware (over USB or Wi-Fi).

If the app can't find the board (some routers and firewalls block `desk-buddy.local`), enter the address Desk Buddy shows when you press and hold its side rail into Settings › Board › Address.

CPU temperature and fan speeds need admin rights and the free [PawnIO](https://pawnio.eu) driver. The first time it runs with admin rights the app offers to install PawnIO (or use **Install PawnIO** under Settings › Board › Sensors), then restarts; without it the board shows "—". Apps you launch from the board still start without admin rights.

## Releasing

Bump `DB_VERSION` in `firmware/platformio.ini` (and `<Version>` in the companion project), then push a tag `vX.Y.Z` that matches. The `release` workflow builds `DeskBuddy.exe`, `firmware.bin` and `desk-buddy-full.bin`, publishes a GitHub Release and deploys the web installer to GitHub Pages (Settings › Pages › Source: GitHub Actions).

## Layout

| Folder | What |
|---|---|
| `firmware/` | PlatformIO project for the ESP32 (LVGL 9 + LovyanGFX) |
| `companion/` | Windows tray app (.NET 8) |
| `tools/` | Font/icon generation, a fake companion for testing |
| `docs/` | Protocol, how to add a page, design and plans |

## Building the firmware

```sh
cd firmware
pio test -e native     # host unit tests
pio run -e cyd -t upload
```

## Hardware notes

- Board: ESP32-2432S028 ("CYD"), USB-C variant, CH340 serial.
- Panel: ST7789 driver (`-DDB_PANEL_ST7789`), confirmed with `invert=0`, `bgr=0`. If another CYD shows wrong colours, press BOOT on the bring-up screen to cycle invert/BGR; the choice is saved to NVS. Build with `-DDB_PANEL_ILI9341` for ILI9341 boards.
- Touch: XPT2046 on its own SPI bus, calibrated on first boot (stored in NVS).

## Licence

MIT. Fonts and icons keep their own licences (see `tools/fonts/README.md`).
