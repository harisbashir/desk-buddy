# Desk Buddy

A touchscreen desk companion built on the ESP32 "Cheap Yellow Display" (ESP32-2432S028, 2.8" 320×240).

- **PC**: CPU, RAM and GPU load and temperatures from a Windows PC, plus one-tap app launchers.
- **Music**: what's playing (Spotify or any Windows media session) with play/pause, next, previous and volume.
- **Printers**: live status and full controls for a Klipper/Moonraker printer, and read-only status for a Bambu Lab printer via Bambu's cloud.
- Pages are modules, so new ones are easy to add.

It works over Wi-Fi; USB-C only powers it. A small Windows tray app (the companion) sends PC stats and media info and runs the button actions.

> Status: work in progress.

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

## Licence

MIT. Fonts and icons keep their own licences (see `tools/fonts/README.md`).
