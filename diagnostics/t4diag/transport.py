"""pyserial is imported lazily: the tests work without it."""

from __future__ import annotations

import queue
import time
from typing import List, Optional, Tuple

PICO_VID = 0x2E8A           # Raspberry Pi
BAUD = 115200               # ignored by USB CDC


def list_ports() -> List[Tuple[str, str]]:
    try:
        from serial.tools import list_ports as lp
    except ImportError:
        return []
    found = []
    for p in lp.comports():
        if p.vid == PICO_VID:
            found.append((p.device, p.description or "Raspberry Pi Pico"))
    # macOS lists each port twice; cu. is the one to open.
    found.sort(key=lambda d: (not d[0].startswith("/dev/cu."), d[0]))
    return [d for d in found if not d[0].startswith("/dev/tty.usbmodem")] or found


class SerialTransport:
    def __init__(self, port: str):
        import serial
        self.name = port
        self._buf = b""
        self._port = serial.Serial(port, BAUD, timeout=0.2, write_timeout=2)
        # May hold half a line.
        self._port.reset_input_buffer()

    def write_line(self, line: str):
        # No flush(): tcdrain has no timeout and hangs on a macOS pty.
        self._port.write((line + "\n").encode("utf-8"))

    def read_line(self, timeout: float) -> Optional[str]:
        end = time.monotonic() + timeout
        while True:
            nl = self._buf.find(b"\n")
            if nl >= 0:
                line, self._buf = self._buf[:nl], self._buf[nl + 1:]
                return line.decode("utf-8", "replace").rstrip("\r")
            chunk = self._port.read(self._port.in_waiting or 1)
            if chunk:
                self._buf += chunk
            elif time.monotonic() >= end:
                return None

    def close(self):
        try:
            self._port.close()
        except Exception:
            pass


def touch_1200(port: str):
    """1200 baud starts the USB bootloader (arduino-pico)."""
    import serial
    try:
        s = serial.Serial(port, 1200)
        s.dtr = False
        time.sleep(0.1)
        s.close()
    except Exception:
        pass


class DemoTransport:

    def __init__(self, device):
        self.device = device
        self.name = "demo"
        self._out = queue.Queue()
        self.device.attach(self._out.put)

    def write_line(self, line: str):
        if self.device.offline:
            raise OSError("Demo device offline")
        self.device.handle(line)

    def read_line(self, timeout: float) -> Optional[str]:
        try:
            return self._out.get_nowait()
        except queue.Empty:
            pass
        self.device.tick()
        if self.device.offline:
            raise OSError("Demo device restarting")
        try:
            return self._out.get(timeout=timeout)
        except queue.Empty:
            return None

    def close(self):
        pass
