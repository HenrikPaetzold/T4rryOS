from __future__ import annotations

import threading
import time
from typing import Callable, Optional

from . import protocol
from .protocol import Reply


class DeviceError(Exception):

    def __init__(self, message: str, code: int = 0):
        super().__init__(message)
        self.code = code


class _Pending:
    def __init__(self):
        self.items = []
        self.final = None
        self.done = threading.Event()


class Device:
    """Thread-safe."""

    def __init__(self, transport,
                 on_event: Optional[Callable[[dict], None]] = None,
                 on_text: Optional[Callable[[str], None]] = None,
                 on_traffic: Optional[Callable[[str, str], None]] = None,
                 on_lost: Optional[Callable[[str], None]] = None):
        self.transport = transport
        self.on_event = on_event or (lambda e: None)
        self.on_text = on_text or (lambda t: None)
        self.on_traffic = on_traffic or (lambda d, l: None)
        self.on_lost = on_lost or (lambda why: None)
        self._ids = protocol.id_sequence()
        self._pending = {}
        self._lock = threading.Lock()
        self._write_lock = threading.Lock()
        self._alive = False
        self._reader = None

    @property
    def name(self) -> str:
        return self.transport.name

    @property
    def alive(self) -> bool:
        return self._alive

    def start(self) -> "Device":
        self._alive = True
        self._reader = threading.Thread(target=self._read_loop, name="t4-reader", daemon=True)
        self._reader.start()
        return self

    def close(self):
        self._alive = False
        try:
            self.transport.close()
        except Exception:
            pass
        self._fail_all("connection closed")

    def request(self, command: str, timeout: float = 3.0, check: bool = False) -> Reply:
        """check=True raises DeviceError on {"ok": false}."""
        if not self._alive:
            raise DeviceError("No device connected")
        with self._lock:
            ident = next(self._ids)
            pending = _Pending()
            self._pending[ident] = pending
        line = protocol.frame(ident, command)
        try:
            self._write(line)
            if not pending.done.wait(timeout):
                raise DeviceError("No answer to '%s' within %.0f s" % (command, timeout))
        finally:
            with self._lock:
                self._pending.pop(ident, None)
        if isinstance(pending.final, Exception):
            raise pending.final
        reply = protocol.to_reply(pending.final, pending.items)
        if check and not reply.ok:
            raise DeviceError(reply.error or "refused", reply.code)
        return reply

    def send_text(self, line: str):
        self._write(line)

    def _write(self, line: str):
        with self._write_lock:
            try:
                self.transport.write_line(line)
            except Exception as e:
                self._lost("Write to %s failed: %s" % (self.transport.name, e))
                raise DeviceError("Write to %s failed: %s" % (self.transport.name, e))
        self.on_traffic(">", line)

    def _read_loop(self):
        while self._alive:
            try:
                raw = self.transport.read_line(0.2)
            except Exception as e:
                self._lost("Connection lost: %s" % (str(e) or "read failed"))
                return
            if raw is None:
                continue
            self._handle(raw)

    def _handle(self, raw: str):
        line = protocol.parse_line(raw)
        self.on_traffic("<", line.raw)
        if line.kind in ("reply", "item"):
            with self._lock:
                pending = self._pending.get(line.id)
            if pending is None:
                return                     # nobody waits for it any more
            if line.kind == "item":
                pending.items.append(line.data)
            else:
                pending.final = line.data
                pending.done.set()
        elif line.kind == "event":
            self.on_event(line.data)
        elif line.raw:
            self.on_text(line.raw)

    def _lost(self, why: str):
        if not self._alive:
            return
        self._alive = False
        self._fail_all(why)
        self.on_lost(why)

    def _fail_all(self, why: str):
        # A restart answers, then drops off: keep that answer.
        with self._lock:
            for p in self._pending.values():
                if not p.done.is_set():
                    p.final = DeviceError(why)
                    p.done.set()

    def status(self) -> dict:
        return self.request("status", check=True).data

    def info(self) -> dict:
        return self.request("info", check=True).data

    def features(self) -> list:
        return self.request("features", check=True).items

    def log(self) -> list:
        return self.request("log", timeout=8.0, check=True).items

    def help(self) -> list:
        return self.request("help", check=True).items


def wait_for(predicate: Callable[[], bool], timeout: float, step: float = 0.25) -> bool:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if predicate():
            return True
        time.sleep(step)
    return predicate()
