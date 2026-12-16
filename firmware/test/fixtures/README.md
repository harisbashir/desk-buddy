# Fixtures

- `moonraker_printing.json`: captured from a real SV06 ACE mid-print with
  `tools/capture_moonraker.py` (read-only `printer.objects.query`).
- `moonraker_idle.json`: made from the printing capture by hand: print_stats
  state `standby` with empty filename and zero durations, virtual_sdcard
  inactive at 0, no display message, heaters off (24.3 / 23.8 °C, targets 0),
  fan 0, idle_timeout `Ready`, no exclude_object objects.
- `bambu_pushall.json`: full A1 mini `push_status` report, shaped after the
  public ha-bambulab test data; mid-print, AMS lite with three spools, slot 1
  (black) active. Serial-free; anything personal replaced with zeros.
- `bambu_delta.json`: the delta that follows it (layer, %, time, nozzle temp).
