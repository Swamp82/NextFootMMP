#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Double-click Windows updater. Flash policy stays in nexfoot_update.py."""
import json
import sys
import time
from pathlib import Path

import nexfoot_paths

# Packaged data replaces the source checkout and the SDK download.
DATA = Path(getattr(sys, "_MEIPASS", nexfoot_paths.ROOT)) / "data"
nexfoot_paths.SDK = DATA / "sdk"
nexfoot_paths.BACKUPS = Path.home() / "Documents" / "Nexfoot backups"

from nexfoot_package import load_package  # noqa: E402
from nexfoot_transport import open_uboot  # noqa: E402
from nexfoot_update import update  # noqa: E402


HELP_AFTER_S = 15
NOT_FOUND_HELP = """
Not found yet. I'm still looking, so leave this window open and try this:
  1. Unplug the USB cable from the pedal.
  2. Switch the pedal off and wait 10 seconds.
     If it won't switch off, hold the power button for about 10 seconds.
  3. Plug the cable straight into the PC, not into a USB hub.
     On a desktop PC, a port on the back is best.
  4. With the pedal still off, connect the cable to it.
     Hold the power button for two seconds and let go.
     The screen should stay dark.
  5. Wait about 10 seconds.
Still nothing? Try another USB port, then another cable. Some cables only charge.
"Unknown USB Device" in Windows means the pedal did not connect properly:
the same steps apply. Nothing has been written to the pedal.

Still waiting for the pedal..."""


def wait_for_pedal():
    started, helped = time.monotonic(), False
    while True:
        try:
            open_uboot().close()
            return
        except RuntimeError as error:
            if "found 0" not in str(error):
                raise
        if not helped and time.monotonic() - started >= HELP_AFTER_S:
            print(NOT_FOUND_HELP)
            helped = True
        time.sleep(1)


def main():
    package = Path(sys.argv[1]) if len(sys.argv) > 1 else DATA / "firmware.nexfoot"
    manifest, image = load_package(package)
    print(f"Nexfoot updater - firmware {manifest['version']}")
    print("Unofficial firmware. Use it at your own risk.\n")
    if "--check" in sys.argv[2:]:
        loader = nexfoot_paths.SDK / "cpu/bd19/tools/bd19loader.bin"
        lock = json.loads((DATA / "dependencies.lock.json").read_text())
        from nexfoot_package import digest
        if digest(loader.read_bytes()) != lock["sdkFiles"]["cpu/bd19/tools/bd19loader.bin"]:
            raise RuntimeError("bundled loader is damaged")
        print("Package and bundled files are valid.")
        return
    print("1. Switch the pedal off and connect it to this PC by USB.")
    print("2. Hold the power button for two seconds while it starts.")
    print("   The screen stays dark in update mode.\n\nWaiting for the pedal...")
    wait_for_pedal()
    print("Found it. Checking compatibility (nothing is written yet)...")
    result = update(package, manifest, image, DATA, write=False)
    if not result["changedSectors"]:
        print("This firmware is already installed.")
        return
    print(f"Compatible. {result['changedSectors']} blocks will be updated.")
    print(f"A full backup is saved first in: {nexfoot_paths.BACKUPS}")
    if input("Type YES to install: ").strip().upper() != "YES":
        print("Cancelled. Nothing was written.")
        return
    print("Installing. Do not unplug the pedal.")
    update(package, manifest, image, DATA, write=True)
    print("\nDone. The new firmware was verified and the pedal has restarted.")
    print("Keep the backup private: it holds your presets and Bluetooth keys.")


if __name__ == "__main__":
    status = 0
    try:
        main()
    except KeyboardInterrupt:
        status = 1
    except Exception as error:  # the window would close before it could be read
        print(f"\nStopped: {error}")
        print("If the pedal does not start, enter update mode again and rerun this program.")
        status = 1
    if "--check" not in sys.argv:
        input("\nPress Enter to close.")
    raise SystemExit(status)
