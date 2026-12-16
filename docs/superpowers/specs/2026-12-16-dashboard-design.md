# v0.2.0: Home dashboard, quick actions, goal timers

Approved by Haris in chat on 2026-12-16 ("looks good").

## Why
The board should open on a glanceable desk dashboard (time, weather, PC load, printers) with a few
one-tap PC controls and two goal timers, and a page with every PC quick action.

## Goals
- **Rail** fits every page with no scrolling: icon-only, 40 px wide, items share the height left by
  the print pill (40 px). Content area becomes 280 px.
- **Home** (first page): clock + date, weather (icon, temperature, high/low), one small CPU/GPU/RAM
  row, SV06 and A1 status lines (tap opens Printers), 3 configurable quick actions, 10 m and 30 m
  goal timers.
- **Goal timers** run on the board (work with the PC off). Running button shows a countdown; tapping
  it asks "Stop timer?". On finish: full-screen pulse for 30 s, RGB LED blinks, backlight wakes;
  a tap dismisses it.
- **Actions page**: volume slider + mute, mic mute (shows state), audio output switch (shows device
  name), lock, sleep (confirm), screenshot (Snipping Tool), Wake-on-LAN from the board.

## Non-goals
Do Not Disturb (Windows has no supported API), Claude usage, alarm sound (board has no speaker).

## Constraints
- No personal data in the repo. Weather sends only the configured city to Open-Meteo.
- Flash is ~82 % used; new icons must stay inside the 358400 B font budget.
- Static .bss is full: large buffers come from the heap at boot.

## Approaches
1. **Board-side timers and clock, PC supplies time/weather/state (chosen).** Timers keep running
   with the PC off; the PC app does the internet work (geocoding, forecast) where it has a UI for
   settings. SNTP is the clock fallback when the PC never connected.
2. Board fetches weather itself over Wi-Fi: needs a city/coords UI on a 320×240 touch screen and
   more TLS code in a nearly full flash.
3. PC-side timers: stop when the PC sleeps, which defeats a desk goal timer.

## Protocol additions (v1, additive)
- `env` (PC→board, on connect and every 10 min):
  `{"t":"env","now":<unix s>,"utc_offset_s":N,"h24":bool,"wx":{"temp":7.2,"hi":9,"lo":2,"kind":"cloudy","day":true,"place":"City"}}`.
  `wx` is omitted when no city is set. Kinds: clear, partly, cloudy, fog, drizzle, rain, snow, storm.
- `pcctl` (PC→board, on connect and on change):
  `{"t":"pcctl","mic":bool|null,"muted":bool,"out":"Speakers","mac":"AA:BB:CC:DD:EE:FF","home":["mic","output","lock"]}`.
  Volume stays in `media.volume`.
- Commands (board→PC): `pc.mic_toggle`, `pc.mute_toggle`, `pc.output_next`, `pc.lock`, `pc.sleep`,
  `pc.screenshot`; volume keeps `media.volume`.
- Home action ids: mic, mute, output, lock, sleep, screenshot.

## Builder's calls
- Both timers may run at once; each finishes on its own.
- Weather older than 2 h is shown as "—".
- 12/24 h follows the Windows short-time format (`h24`).
- A debug env (`cyd_debug`) adds `#`-prefixed serial commands for screenshots and fake data; it is
  never shipped.
