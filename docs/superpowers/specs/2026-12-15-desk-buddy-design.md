# Desk Buddy — design

Date: 2026-12-15 · Status: draft for approval

## Intent

A small touchscreen that sits anywhere on the desk (or elsewhere in the house) and puts three
things at a glance without switching windows on the PC:

1. the Windows gaming PC's health (CPU, RAM, GPU) plus one-tap app launchers,
2. Spotify playback and controls,
3. the 3D printers: the Klipper-based Sovol SV06 ACE (which has **no screen of its own**, so this
   becomes its control panel) and the Bambu Lab A1 mini (status only).

It must be easy to add more pages later. The UI should feel calm and finished, following Apple's
Human Interface Guidelines translated to a 2.8" screen.

## Goals

- Works over **Wi-Fi**, so the board can be placed anywhere; USB-C only powers it (and is a wired
  fallback / flashing port).
- PC page: CPU load + temp, RAM used, GPU load + temp + VRAM; app-launch buttons on the right.
- Media page: track, artist, album art, previous / play-pause / next, system volume.
- Printers page: Sovol live status with deep controls; A1 mini read-only status.
- Printer page keeps working when the gaming PC is off.
- New pages are added as one self-contained module.
- Public GitHub repo with no personal data (addresses, tokens, Wi-Fi) in it.

## Non-goals

- No camera / video feeds.
- No control of the Bambu printer (status only), no Bambu LAN / Developer mode.
- The Ender 3 S1 Pro is not shown.
- No macOS/Linux companion (Windows only for now; the protocol does not prevent adding one).
- No Spotify Web API (works with free Spotify; no OAuth app needed).

## Anti-goals (failure even if it "works")

- An accidental touch starting, cancelling, or crashing a print, or moving the toolhead mid-print.
- A cluttered, dashboard-template look with tiny text that cannot be read from arm's length.
- Secrets or LAN details committed to the public repo.
- The companion needing manual IP entry or re-pairing after every reboot.

## Hardware and constraints

- ESP32-2432S028 "CYD", USB-C variant: ESP32-D0WD-V3, 4 MB flash, **no PSRAM**, CH340 serial.
  2.8" 320×240 TFT (USB-C batches are usually **ST7789**, sometimes ILI9341; make the driver a
  build flag, verify on first boot), **XPT2046 resistive** touch on its own SPI bus, RGB LED,
  LDR, microSD slot.
- Resistive touch: taps are fine, long swipes are unreliable, needs calibration (stored in NVS).
- RAM budget is the main risk: LVGL + 1 TLS connection (Bambu cloud MQTT) + 2 plain WebSockets
  must fit in ~300 KB internal heap. Use partial LVGL draw buffers (≈ 320×24 px ×2), stream-parse
  large JSON with ArduinoJson filters, keep only one TLS session.
- Flash: two OTA app slots (~1.9 MB each) + small LittleFS for app icons and config cache.

## Approaches considered

| | How it works | Trade-off |
|---|---|---|
| **A. Board talks to printers itself; PC companion handles PC stats, media and app launching** (chosen) | Board connects to Moonraker and Bambu cloud directly; companion pushes stats/media over Wi-Fi and executes button commands | Printers work with the PC off; costs firmware effort and RAM for the Bambu TLS session |
| B. PC companion does everything, board is a thin screen | Companion polls printers too and streams view data | Simplest firmware; board is useless when the PC is off |
| C. Home Assistant (or similar hub) in the middle | Board reads entities from HA | Extra system to run and maintain for one desk gadget |

Haris picked **A**.

Bambu: Haris uses the printer in cloud mode and does not want LAN-only mode. Chosen: read status
from Bambu's cloud MQTT using his account token (unofficial API, same as the Home Assistant
integration). It may break if Bambu changes it; the card then shows "Bambu unavailable" and the
rest of the device is unaffected.

## Architecture

```
               Wi-Fi (LAN)                                    Internet
 ┌──────────────┐  WebSocket (JSON)   ┌───────────────┐   MQTT/TLS   ┌──────────────┐
 │ Windows      │◀───────────────────▶│  Desk Buddy   │─────────────▶│ Bambu cloud  │
 │ companion    │  stats, media,      │  (ESP32 CYD)  │  status only │ (A1 mini)    │
 │ (tray app)   │  icons ▶ / cmds ◀   │               │              └──────────────┘
 └──────────────┘  USB serial = same  │               │  WebSocket JSON-RPC
                   protocol fallback  │               │─────────────▶ Moonraker (SV06 ACE)
                                      └───────────────┘
```

### Firmware (ESP32)

- PlatformIO, Arduino framework (espressif32), **LVGL 9**, LovyanGFX (display + XPT2046),
  ArduinoJson 7, AsyncTCP/ESPAsyncWebServer (WebSocket server), arduinoWebSockets (Moonraker
  client), PubSubClient or esp-mqtt (Bambu, TLS), ESPmDNS, Preferences (NVS), LittleFS.
- **Page registry**: each page is a module implementing a small interface
  (`id`, `title`, `icon`, `create(parent)`, `onShow()`, `onHide()`, `onData(topic, json)`).
  Pages register in one list; the navigation rail and data routing are generated from it. Adding a
  page = one new file + one line in the registry.
- **Data bus**: services (Companion link, Moonraker, Bambu) publish typed state structs; pages
  subscribe. UI updates happen only on the LVGL task (services post to a queue), so no LVGL calls
  from network callbacks.
- **Provisioning**: first boot (or no Wi-Fi) starts a captive portal AP `DeskBuddy-Setup`
  (WiFiManager-style) to enter Wi-Fi. Everything else (Moonraker URL, Bambu token/serial, apps)
  is pushed from the companion and stored in NVS. Nothing personal is compiled in.
- **Pairing**: when the companion first connects, the board shows a 6-digit code; entering it in
  the companion stores a shared key on both sides. Every WebSocket session authenticates with it.
  Unpaired clients get read-only status at most, never commands.
- **OTA**: companion can push a new firmware image over Wi-Fi (ArduinoOTA/HTTP update with the
  pairing key). Display stays on a progress screen during update.
- **Screen**: backlight dims after idle (configurable), LDR-based auto brightness optional, wakes on
  touch. Idle state shows the current page, not a screensaver.

### Moonraker (Sovol SV06 ACE)

- WebSocket JSON-RPC to `ws://<moonraker>/websocket`; `printer.objects.subscribe` for
  `print_stats, virtual_sdcard, display_status, extruder, heater_bed, fan, gcode_move,
  toolhead, idle_timeout, exclude_object, filament_switch_sensor filament_sensor, webhooks`.
  Moonraker on the printer is reachable on the LAN without an API key today; the client still
  supports an optional API key header.
- Commands via `printer.gcode.script`, `printer.print.pause/resume/cancel/start`,
  `printer.emergency_stop`, `printer.firmware_restart`, `server.files.list` (roots `gcodes`,
  including the `USB` link), `printer.objects.list` to discover `gcode_macro *` at runtime.
- Reconnects with backoff; shows "Klipper not ready" / "Printer offline" states with the reason
  from `webhooks.state_message`.

### Bambu A1 mini (cloud, read-only)

- Login is done **by the companion** (needs the emailed verification code; typing on 2.8" is bad):
  `api.bambulab.com` user login → verification code flow → access token + refresh token; device
  list via the bind API gives the printer serial; uid from the user profile.
  Region default global (`us.mqtt.bambulab.com`), China endpoint selectable.
- Companion sends `{token, uid, serial, region}` to the board, which stores it in NVS; the board
  connects to the MQTT broker over TLS (user `u_<uid>`, password = token), subscribes to
  `device/<serial>/report`, and merges delta reports into a state struct (A1 series send deltas;
  request a full `pushall` on connect and at most every 5 minutes).
- Shown: state (idle / printing / paused / finished / error), %, remaining time, layer x/y, nozzle
  and bed temps, file name, AMS lite active slot colour if present, HMS error text if present.
- Token renewal: companion refreshes before expiry (~90 days) and re-pushes; if it cannot, the card
  says "Sign in again in Desk Buddy on your PC".
- The password is never stored anywhere; the token lives only in the companion's protected store
  (Windows DPAPI) and the board's NVS.

### Windows companion

- **.NET 8, WinForms tray app** (no window unless opened), single self-contained `DeskBuddy.exe`
  (win-x64). Starts with Windows (per-user Run key), runs as normal user.
- **Discovery**: finds the board via mDNS (`_deskbuddy._tcp`), falls back to a manual address, and
  to USB serial (CH340) if the board is plugged into this PC. Reconnects automatically.
- **Stats** (1 Hz): LibreHardwareMonitorLib for CPU load/temp, GPU load/temp/VRAM (NVIDIA, AMD,
  Intel), RAM. CPU temperature needs admin + the PawnIO driver on current LHM; if unavailable the
  companion shows CPU temp as "—" and offers an optional elevated helper. GPU and load metrics work
  without admin.
- **Media**: Windows `GlobalSystemMediaTransportControlsSessionManager` (SMTC) — prefer the
  Spotify session, else the current session. Title, artist, album art (resized to 96×96 RGB565 by
  the companion), playing state, position if exposed. Controls: play/pause, next, previous; system
  volume via Core Audio.
- **App launchers**: up to 6 entries configured in the companion (name, target: exe path or URI
  such as `spotify:`, optional args). The companion extracts each icon, renders it to 48×48 RGB565
  and sends it once (board caches in LittleFS). The board only sends "launch slot N"; the companion
  launches only configured entries (never an arbitrary command).
- **Settings window**: Board (pairing, status, firmware update), Apps, Printers (Moonraker URL,
  Bambu sign-in), Display (brightness, idle timeout). Follows Windows light/dark theme.

### Protocol (companion ⇄ board)

JSON text frames over WebSocket (`ws://desk-buddy.local:81/ws`), or newline-delimited JSON over
USB serial at 921600 baud. Envelope `{ "t": "<type>", ... }`, versioned with `"v": 1` in `hello`.

- Companion → board: `hello`, `auth`, `stats`, `media`, `media_art` (binary frame), `apps`,
  `app_icon` (binary), `config` (moonraker, bambu, display), `ota_begin/ota_chunk/ota_end`.
- Board → companion: `hello`, `pair_code`, `cmd` (`media.playpause|next|prev|volume`,
  `app.launch {slot}`), `state` (board info, Wi-Fi RSSI, firmware version).

Keep the protocol documented in `docs/protocol.md`; it is the seam for future companions/pages.

## UI design (Apple HIG translated to 320×240)

### Scale

2.8" at 320×240 ≈ 143 ppi; 1 iOS point ≈ 1.14 px. Viewed at desk distance (50–70 cm, about twice
phone distance), so sizes go **up** from the phone minimums:

- Touch targets ≥ 40×40 px (≈ HIG 44 pt default; `accessibility.md › Offer sufficiently sized
  controls`), ≥ 8 px between bezelled controls. Resistive touch makes this non-negotiable.
- Type (Inter, open-source SF-like; SF Pro's licence forbids use on non-Apple hardware):
  caption 12 px medium (minimum, labels only), body 16 px regular, headline 18 px semibold,
  title 24 px semibold, numerals 32/44 px semibold with tabular figures. No light/thin weights
  (`typography.md › In general, avoid light font weights`).
- Icons: Lucide (ISC licence) subset rendered as an LVGL font, weight matched to text. (SF Symbols
  cannot be used off-platform.)

### Colour (dark only — the device is an ambient display)

Based on Apple's dark system palette, contrast computed against card colour #1C1C1E:

| Role | Hex | Use | Contrast on card |
|---|---|---|---|
| Background | #000000 | screen | — |
| Card (elevated) | #1C1C1E | grouped content | — |
| Card pressed / control fill | #2C2C2E | buttons, segments | — |
| Label | #FFFFFF | primary text | 17.0:1 |
| Secondary label | #A1A1A6 | units, captions | 6.6:1 |
| Accent | #0A84FF | interactive / selected only | 4.7:1 |
| OK / printing | #30D158 | running state | 8.4:1 |
| Warning / heating / paused | #FF9F0A | transitional state | 8.3:1 |
| Destructive / error | #FF453A | cancel, e-stop, faults | 5.0:1 |

One colour means one thing (`color.md › Avoid using the same color to mean different things`);
state is always also written in text or shape, never colour alone.

### Navigation

- **Left navigation rail** (48 px wide, full height): one icon + single-word label per page
  (PC, Music, Printers, …), filled icon + accent for the current page. This is the HIG tab bar
  turned sideways for landscape: always visible, navigates and never acts
  (`tab-bars.md › Use a tab bar to support navigation, not to provide actions`). Fits 4 pages
  at 60 px each; with 5+ pages items shrink to 48 px; beyond 5 the rail scrolls.
- Swiping left/right between pages also works but is never the only way (resistive swipes are
  unreliable).
- **Signature element: the print pill.** While any printer is printing, the bottom of the rail
  shows a small progress ring with % (green; orange when paused, red on error). Tapping it jumps
  to that printer. Print progress follows you on every page — the thing that makes this a
  desk *buddy* rather than a dashboard. Everything else stays quiet.

### Page sketches (content area 272×240)

PC

```
┌──┬──────────────────────────────┬───────────┐
│PC│  CPU          GPU            │ ▢Spotify  │
│  │  ◯ 34%        ◯ 61%          │ ▢Discord  │
│♪ │  62°C         71°C           │ ▢Steam    │
│  │  RAM 18.4/32 GB ▓▓▓▓▓░░░     │ ▢Chrome   │
│⎙ │  VRAM 6.1/12 GB ▓▓▓▓░░░░     │ ▢Files    │
│◔ │  (PC offline → "Waiting for  │ ▢Settings │
│42│   your PC" + last seen)      │           │
└──┴──────────────────────────────┴───────────┘
```
Rings are determinate progress indicators (`progress-indicators.md`); ring colour stays neutral
white, turning orange only above a configurable temperature threshold (warning means one thing).
Launchers are a 1×6 or 2×3 column of 40 px rows with icon + name; press state on every button
(`buttons.md › Always include a press state for a custom button`).

Music

```
┌──┬─────────────────────────────────────────┐
│  │ ┌──────┐  Song Title That May Be Long…  │
│  │ │ art  │  Artist                        │
│  │ │96×96 │  Spotify                       │
│  │ └──────┘  ▬▬▬▬▬▬▬▬▬●───── 2:14 / 3:40   │
│  │      ⏮        ⏯ (56px)        ⏭       │
│  │  🔈 ────────●──────── 🔊               │
└──┴─────────────────────────────────────────┘
```

Printers (overview) — one card per printer; tap the Sovol card for its control view.

```
┌──┬──────────────────────┬──────────────────┐
│  │ SV06 ACE   ● Printing│ A1 mini   ● Idle │
│  │ benchy.gcode         │                  │
│  │ ◯ 42%   1h 12m left  │  Nozzle 25°      │
│  │ L 38/90              │  Bed 24°         │
│  │ 215° / 60°           │                  │
│  │        Controls ›    │  Cloud · read-only│
└──┴──────────────────────┴──────────────────┘
```

Sovol control view — a pushed view with a back button (‹ Printers) and a **segmented control**
across the top: Status · Temps · Move · Macros · Files. The rail stays visible.

- **Status**: progress ring, file, ETA, layer, live temps; Pause/Resume (primary), Cancel
  (destructive, confirm sheet "Cancel print? — Cancel Print / Keep Printing"; per
  `alerts.md`, Cancel-style button never default); speed % and flow % steppers; Z babystep
  ±0.01/0.05 mm with current offset; part fan slider; exclude object list when the file defines
  objects.
- **Temps**: nozzle and bed targets with steppers (±5 °C, tap number for keypad), preset buttons
  discovered from `PREHEAT_*` macros (today PLA / PETG / TPU), Cooldown.
- **Move**: Home All / X / Y / Z, jog pad X/Y and Z with step selector 0.1 / 1 / 10 mm,
  extrude / retract 10 mm (only when nozzle ≥ 170 °C), Motors off. **Whole tab disabled while a
  print is running or paused**, with the reason shown.
- **Macros**: grid of buttons generated from `gcode_macro *` (hiding internal ones such as
  PAUSE/RESUME/CANCEL_PRINT and names starting with `_`); macros with parameters run with their
  defaults. Long-running macros show a busy state on the button.
- **Files**: list of `gcodes` (including the USB folder), newest first, with print time estimate;
  tap → confirm sheet "Print benchy.gcode?" → Start Print. Disabled while printing.
- **Always reachable** (top-right of the control view): Emergency stop — **press and hold 1.5 s**
  with a filling ring; Firmware restart sits in an overflow (⋯) with confirmation.

### States and feedback

- Every network-backed view has three states: connecting (skeleton values + spinner), live,
  unavailable (plain sentence + what to do, e.g. "Turn on the companion on your PC").
- Commands give immediate in-place feedback (button busy → result), not alerts
  (`feedback.md`). Errors from Klipper show as a dismissible banner with Klipper's message.
- Titles and buttons use title-style capitalisation consistently (Start Print, Keep Printing).

## Delivery to the Windows PC

- **GitHub Actions** builds both parts on every tag `vX.Y.Z`:
  - companion: `dotnet publish -r win-x64 --self-contained -p:PublishSingleFile=true` on a
    Windows runner → `DeskBuddy.exe`, attached to the GitHub Release;
  - firmware: PlatformIO build → `firmware.bin` (OTA) + merged `desk-buddy-full.bin` (first flash).
- **First install on the gaming PC**: download `DeskBuddy.exe` from the repo's Releases page, run
  it once (it copies itself to `%LOCALAPPDATA%\DeskBuddy`, adds itself to startup). Unsigned exe →
  SmartScreen "More info → Run anyway" the first time.
- **First firmware flash**: either from the Linux dev box over USB (now), or from any PC with a
  browser via an **ESP Web Tools** flash page published on GitHub Pages (Chrome/Edge, USB-C cable).
- **Updates**: companion checks GitHub Releases daily, offers to update itself and to push the new
  firmware to the board over Wi-Fi (OTA). No cable needed after the first flash.

## Repo layout

```
desk-buddy/
  firmware/           PlatformIO project (src/pages, src/services, src/ui, lib/, partitions.csv)
  companion/          .NET 8 solution (DeskBuddy.Companion, DeskBuddy.Protocol, tests)
  tools/              font/icon conversion scripts, protocol test client (Python)
  web-flasher/        ESP Web Tools page for GitHub Pages
  docs/               protocol.md, adding-a-page.md, superpowers/specs
  .github/workflows/  build + release
  README.md, LICENSE (MIT)
```

## Testing

- Firmware: native PlatformIO unit tests for protocol parsing, state merging (Bambu deltas,
  Moonraker updates), page registry; on-device smoke test checklist (touch calibration, each page,
  each state). A Python test client in `tools/` impersonates the companion so the firmware can be
  driven from Linux.
- Companion: xUnit tests for protocol, config, Bambu login flow (mocked HTTP), app launch
  allow-list. Hardware sensors and SMTC are behind interfaces with fakes; real behaviour can only be
  verified on the Windows PC.
- Moonraker integration verified against the real SV06 ACE (read-only calls first; motion and
  heating commands only with Haris present).

## Decided by Haris

- Approach A; Wi-Fi first, USB-C for power/fallback; Windows gaming PC as the stats source.
- Printers: Sovol SV06 ACE (full controls) and Bambu A1 mini (cloud status only, no LAN mode). No
  Ender. No video.
- Sovol control set as listed (Status, Temps, Move, Macros, Files, e-stop); can change later.
- Apple-HIG-led, landscape, beautiful UI; extensible pages; public GitHub repo.

## Builder's calls (made in this doc, open to change)

- Repo name `desk-buddy`, MIT licence, folder `~/development/embedded/esp32/desk-buddy`.
- LVGL 9 + LovyanGFX on Arduino/PlatformIO; .NET 8 WinForms tray companion.
- Left navigation rail instead of a bottom tab bar (landscape height is scarce); dark-only theme.
- Inter + Lucide instead of SF Pro / SF Symbols (licensing).
- Captive-portal Wi-Fi setup; all other config pushed from the companion; pairing code.
- Bambu login in the companion, MQTT on the board; global region default.
- CPU temperature optional (needs admin + PawnIO); GPU/load without admin.
- Up to 6 app launchers with icons extracted on the PC.
- E-stop as press-and-hold; Move and Files disabled during prints.
- OTA updates from the companion; GitHub Releases + Pages web flasher for distribution.

## Left to the builder

- Exact LVGL widget styling, animation timing (short, ≤ 200 ms, none on frequent taps).
- Partition table details, task priorities/stack sizes, reconnect backoff values.
- Companion settings window layout (standard WinForms controls, Windows conventions).
