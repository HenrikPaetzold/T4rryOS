"""The demo device behind a pseudo-terminal (macOS, Linux).

    python -m t4diag.virtual [scenario]     prints the port, serves until Ctrl+C
"""

from __future__ import annotations

import os
import pathlib
import select
import shutil
import sys
import tempfile
import threading
import time
from typing import Optional

from .fake import FakeDevice

BOOT_INFO = "UF2 Bootloader v1.0\nModel: Raspberry Pi RP2350\nBoard-ID: RP2350\n"
BOOTSEL_TIMEOUT_S = 90.0      # nobody copies: the device comes back unchanged


class Unsupported(Exception):
    pass


class VirtualDevice:
    def __init__(self, scenario: str = "normal", drive_root: Optional[pathlib.Path] = None):
        if not hasattr(os, "openpty"):
            raise Unsupported("no pseudo-terminals on this system; use --demo")
        import tty
        self.fake = FakeDevice(scenario)
        self.fake.on_bootsel = self._bootsel
        self.master, self.slave = os.openpty()
        # No echo, no line editing.
        tty.setraw(self.master)
        tty.setraw(self.slave)
        self.port = os.ttyname(self.slave)
        self.drive_root = pathlib.Path(drive_root or tempfile.mkdtemp(prefix="t4-boot-"))
        self.drive = self.drive_root / "RP2350"
        self._bootsel_since = None
        self._buf = b""
        self._stop = threading.Event()
        self._lock = threading.Lock()
        self.fake.attach(self._send)
        self.flashed = []                 # (revision, layout) per image
        self._thread = threading.Thread(target=self._serve, name="t4-virtual", daemon=True)

    def start(self) -> "VirtualDevice":
        self._thread.start()
        return self

    def stop(self):
        self._stop.set()
        self._thread.join(timeout=2)
        for fd in (self.master, self.slave):
            try:
                os.close(fd)
            except OSError:
                pass
        shutil.rmtree(self.drive_root, ignore_errors=True)

    def _send(self, line: str):
        with self._lock:
            try:
                os.write(self.master, (line + "\n").encode())
            except OSError:
                pass

    def _serve(self):
        while not self._stop.is_set():
            r, _, _ = select.select([self.master], [], [], 0.1)
            if r:
                try:
                    chunk = os.read(self.master, 4096)
                except OSError:
                    break
                self._buf += chunk
                while b"\n" in self._buf or b"\r" in self._buf:
                    cut = min(i for i in (self._buf.find(b"\n"), self._buf.find(b"\r")) if i >= 0)
                    line, self._buf = self._buf[:cut], self._buf[cut + 1:]
                    if line and not self.fake.offline:
                        self.fake.handle(line.decode("utf-8", "replace"))
            if not self.fake.offline:
                self.fake.tick()
            self._watch_drive()

    def _bootsel(self):
        self.fake.restart(BOOTSEL_TIMEOUT_S)
        self.drive.mkdir(parents=True, exist_ok=True)
        (self.drive / "INFO_UF2.TXT").write_text(BOOT_INFO)
        self._bootsel_since = time.monotonic()

    def _watch_drive(self):
        if self._bootsel_since is None:
            return
        images = list(self.drive.glob("*.uf2"))
        if images:
            time.sleep(0.3)               # let the copy finish
            from . import firmware
            try:
                img = firmware.read_image(images[0])
                self.fake.flash(img.revision or "virtual", img.layout)
                self.flashed.append((img.revision, img.layout))
            except Exception:
                pass                      # as the bootloader does
            self._close_drive(back_in=2.0)
        elif time.monotonic() - self._bootsel_since > BOOTSEL_TIMEOUT_S:
            self._close_drive(back_in=0.0)

    def _close_drive(self, back_in: float):
        shutil.rmtree(self.drive, ignore_errors=True)
        self._bootsel_since = None
        self.fake.offline_until = time.monotonic() + back_in
        self.fake.booted = time.monotonic() + back_in


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    scenario = argv[0] if argv else "normal"
    try:
        vd = VirtualDevice(scenario).start()
    except Unsupported as e:
        print(e, file=sys.stderr)
        return 2
    print("virtual T4rry on %s  (scenario %s)" % (vd.port, scenario))
    print("  console:  diagnostics/t4rry-diag --port %s" % vd.port)
    print("  by hand:  screen %s 115200" % vd.port)
    print("  boot drive appears under %s on 'reboot bootsel'" % vd.drive_root)
    print("Ctrl+C ends it.")
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    vd.stop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
