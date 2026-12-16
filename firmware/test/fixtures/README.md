# Fixtures

- `moonraker_printing.json`: captured from a real SV06 ACE mid-print with
  `tools/capture_moonraker.py` (read-only `printer.objects.query`).
- `moonraker_idle.json`: made from the printing capture by hand: print_stats
  state `standby` with empty filename and zero durations, virtual_sdcard
  inactive at 0, no display message, heaters off (24.3 / 23.8 °C, targets 0),
  fan 0, idle_timeout `Ready`, no exclude_object objects.

The Bambu report fixtures moved to `companion/tests/DeskBuddy.Core.Tests/Fixtures/`:
the PC app now talks to Bambu's cloud.
