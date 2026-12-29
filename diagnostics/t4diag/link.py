from __future__ import annotations

import pathlib
import threading
import time
from typing import Callable, Optional

from . import firmware, transport
from .client import Device, DeviceError


def describe(e: Exception, port) -> str:
    text = str(e)
    if isinstance(e, DeviceError):
        return "%s opened, but %s" % (port, text[0].lower() + text[1:])
    if isinstance(e, FileNotFoundError) or "No such file" in text:
        return "%s does not exist" % port
    if isinstance(e, PermissionError) or "Permission denied" in text:
        return "No permission to open %s (Linux: add yourself to the group dialout)" % port
    if "busy" in text.lower() or "Errno 16" in text:
        return "%s is in use by another program" % port
    return text or e.__class__.__name__


class Link:
    def __init__(self, port: Optional[str] = None, demo: Optional[str] = None,
                 virtual: Optional[str] = None,
                 on_event: Callable[[dict], None] = lambda e: None,
                 on_text: Callable[[str], None] = lambda t: None,
                 on_traffic: Callable[[str, str], None] = lambda d, l: None,
                 on_state: Callable[[str], None] = lambda s: None):
        self.port = port
        self.fake = None
        self.virtual = None
        if virtual is not None:
            from .virtual import VirtualDevice
            self.virtual = VirtualDevice(virtual or "normal").start()
            self.fake = self.virtual.fake
            self.port = self.virtual.port
        elif demo is not None:
            from .fake import FakeDevice
            self.fake = FakeDevice(demo or "normal")
        self.on_event, self.on_text, self.on_traffic, self.on_state = on_event, on_text, on_traffic, on_state
        self.device: Optional[Device] = None
        self.last_error = ""
        self._lock = threading.Lock()
        self.paused = False             # the update owns the line

    @property
    def demo(self) -> bool:
        return self.fake is not None

    @property
    def in_process(self) -> bool:
        return self.fake is not None and self.virtual is None

    @property
    def connected(self) -> bool:
        return self.device is not None and self.device.alive

    @property
    def where(self) -> str:
        return self.device.name if self.connected else (self.port or "")

    def connect(self) -> bool:
        with self._lock:
            if self.connected:
                return True
            dev = None
            port = self.port
            try:
                if self.in_process:
                    if self.fake.offline:
                        raise OSError("Demo device restarting")
                    t = transport.DemoTransport(self.fake)
                else:
                    if not port:
                        ports = transport.list_ports()
                        if not ports:
                            raise OSError("No Raspberry Pi Pico found on USB")
                        port = ports[0][0]
                    t = transport.SerialTransport(port)
                dev = Device(t, on_event=self.on_event, on_text=self.on_text,
                             on_traffic=self.on_traffic, on_lost=self._lost).start()
                dev.request("info", timeout=2.0, check=True)
            except Exception as e:
                self.last_error = describe(e, port if not self.in_process else "demo")
                if dev is not None:
                    dev.close()
                return False
            self.device = dev
            self.last_error = ""
        self.on_state("connected")
        return True

    def _lost(self, why: str):
        self.last_error = why
        self.on_state("lost")

    def close(self):
        if self.device:
            self.device.close()
        self.device = None

    def shutdown(self):
        self.close()
        if self.virtual is not None:
            self.virtual.stop()

    def request(self, command: str, timeout: float = 3.0):
        if not self.connected:
            raise DeviceError("No device connected")
        return self.device.request(command, timeout=timeout)

    def reconnect(self, timeout: float) -> bool:
        self.close()
        end = time.monotonic() + timeout
        time.sleep(1.0)
        while time.monotonic() < end:
            if self.connect():
                return True
            time.sleep(1.0)
        return False

    def bootloader(self, timeout: float):
        """None: flash_drive tries picotool."""
        self.close()
        if self.in_process:
            time.sleep(1.5)
            return pathlib.Path("DEMO-RP2350")
        roots = [self.virtual.drive_root] if self.virtual is not None else []
        end = time.monotonic() + timeout
        touched = False
        while time.monotonic() < end:
            drive = firmware.find_bootloader_drive(roots)
            if drive:
                return drive
            # 1200-baud touch, for a device that does not answer.
            if not touched and time.monotonic() > end - timeout + 6 and self.port:
                transport.touch_1200(self.port)
                touched = True
            time.sleep(0.5)
        return None

    def flash_drive(self, image: firmware.Image, drive, log: Callable[[str], None]):
        if self.in_process:
            for pct in (10, 35, 60, 85, 100):
                log("Demo: %d %% of the image written" % pct)
                time.sleep(0.4)
            self.fake.flash(image.revision or "demo-new", image.layout)
            self.fake.restart(2.0)
            log("Bootloader took the image; the device restarts")
            return
        if drive is None:
            firmware.load_with_picotool(image, log)
        else:
            firmware.copy_to_drive(image, drive, log)
