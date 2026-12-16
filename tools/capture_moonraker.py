#!/usr/bin/env python3
"""Capture read-only Moonraker data as test fixtures.

Usage:
  capture_moonraker.py URL NAME     e.g. capture_moonraker.py http://printer.local:7125 idle

Writes firmware/test/fixtures/moonraker_<NAME>.json: the result of
printer.objects.query for the objects the board subscribes to (the same
shape as the printer.objects.subscribe result). Only GET requests are made;
nothing on the printer changes. Check the file for personal data (file
names, host names) before committing it.
"""
import json
import pathlib
import sys
import urllib.request

OBJECTS = ["print_stats", "virtual_sdcard", "display_status", "extruder", "heater_bed", "fan",
           "gcode_move", "toolhead", "idle_timeout", "exclude_object",
           "filament_switch_sensor filament_sensor", "webhooks"]


def get(url):
    with urllib.request.urlopen(url, timeout=5) as r:
        return json.load(r)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    base, name = sys.argv[1].rstrip("/"), sys.argv[2]
    query = "&".join(urllib.request.quote(o) for o in OBJECTS)
    result = get(f"{base}/printer/objects/query?{query}")["result"]
    out = pathlib.Path(__file__).resolve().parent.parent / "firmware/test/fixtures" / f"moonraker_{name}.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(result, indent=1) + "\n")
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
