"""Serial protocol t4/1 (logic/SerialProtocol.h). Standard library only."""

from __future__ import annotations

import json
from dataclasses import dataclass, field
from typing import Any, Optional

PROTOCOL_VERSION = 1
LINE_MAX = 96          # SERIAL_LINE_MAX
ID_MAX = 8


@dataclass
class Line:
    kind: str                      # "reply", "item", "event" or "text"
    id: Optional[str] = None
    data: dict = field(default_factory=dict)
    raw: str = ""


@dataclass
class Reply:
    ok: bool
    data: dict = field(default_factory=dict)
    items: list = field(default_factory=list)
    code: int = 200
    error: Optional[str] = None

    def __getitem__(self, key: str) -> Any:
        return self.data[key]

    def get(self, key: str, default: Any = None) -> Any:
        return self.data.get(key, default)


class ProtocolError(Exception):
    pass


def parse_line(raw: str) -> Line:
    line = raw.rstrip("\r\n")
    if line.startswith("! "):
        try:
            data = json.loads(line[2:])
            if isinstance(data, dict):
                return Line("event", data=data, raw=line)
        except ValueError:
            pass
        return Line("text", raw=line)
    if line.startswith("@"):
        head, sep, body = line.partition(" ")
        if sep:
            ident = head[1:]
            item = ident.endswith("+")
            if item:
                ident = ident[:-1]
            if 0 < len(ident) <= ID_MAX and ident.isalnum():
                try:
                    data = json.loads(body)
                except ValueError:
                    data = None
                if isinstance(data, dict):
                    return Line("item" if item else "reply", id=ident, data=data, raw=line)
    return Line("text", raw=line)


def to_reply(final: dict, items: list) -> Reply:
    ok = bool(final.get("ok"))
    data = {k: v for k, v in final.items() if k not in ("ok", "code", "error")}
    return Reply(ok=ok, data=data, items=items,
                 code=int(final.get("code", 200 if ok else 500)),
                 error=final.get("error"))


def frame(ident: str, command: str) -> str:
    line = "@%s %s" % (ident, command.strip())
    if len(line) > LINE_MAX:
        raise ProtocolError("request longer than %d characters" % LINE_MAX)
    if "\n" in command or "\r" in command:
        raise ProtocolError("a request is one line")
    return line


def id_sequence():
    """Base 36."""
    n = 0
    digits = "0123456789abcdefghijklmnopqrstuvwxyz"
    while True:
        n = (n + 1) % (36 ** 4)
        x, s = n, ""
        while True:
            x, r = divmod(x, 36)
            s = digits[r] + s
            if not x:
                break
        yield s


# As in SerialProtocol.cpp: name -> (args, summary, writes)

COMMANDS = [
    "help", "info", "status", "log", "diag", "ack", "time", "tz", "trip", "set", "pin", "wifi", "soc", "sync",
    "full", "portal", "io", "readings", "features", "feature", "mute", "unmute", "chime", "reboot", "forget", "reset",
]

HELP = {
    'help': ('', 'list the commands', False),
    'info': ('', 'firmware, build and hardware flags', False),
    'status': ('', 'live readings, the same fields as the portal', False),
    'log': ('[clear]', "fault log, newest last; 'log clear' empties it and the diagnostic records", False),
    'diag': ('', 'diagnostic records as CSV: firmware builds, a summary per code, the ring', False),
    'ack': ('', 'acknowledge the internal-error alarm', True),
    'time': ('[<unix>]', 'read the clock, or set it (seconds, UTC)', False),
    'tz': ('[<minutes> eu|fixed]', 'time zone: winter offset from UTC and summer time rule', False),
    'trip': ('<days> | end <unix>', 'start a trip of n days (0 ends it), or move its end', True),
    'set': ('<key> <value>', 'reservePct, storagePct, manualDailyAh (start value, 0 = none), bpCutoffV', True),
    'pin': ('[<digits> | clear]', 'show the settings PIN, set it, or clear it', True),
    'wifi': ('<password> | default', "the portal's WiFi password (8-63, no spaces); from its next start", True),
    'soc': ('<percent>', 'set the state of charge by hand (estimated, not synced)', True),
    'sync': ('', 'mark the pack full and synced now (commissioning)', True),
    'full': ('', 'charge to 100 % until the next sync', True),
    'portal': ('on | off', 'bring the WiFi portal up or take it down', True),
    'io': ('', 'the terminals IO1-IO4 of hardware2: role, output, reading', False),
    'readings': ('', 'values from the connectors and inputs of hardware2', False),
    'features': ('', 'feature groups: switch, mute, timings', False),
    'feature': ('<group> on|off | <group> <key> <value>', 'switch a group for good, or set one of its timings', True),
    'mute': ('<group> <minutes>|boot', 'silence a group for a while, or until the next restart', True),
    'unmute': ('<group> | all', 'end a mute', True),
    'chime': ('<name> | all', 'play a chime, even when muted: buzzer test', True),
    'reboot': ('[bootsel] [force]', "save the counter, restart; 'bootsel' for a firmware update", True),
    'forget': ('', 'forget daily figure, unseen loss, charge efficiency', True),
    'reset': ('', 'wipe the flash: settings, PIN, WiFi, learned, counter, logs; restarts', True),
}

CHIMES = ["portalUp", "accepted", "failed", "portalDown", "pinReset",
          "apFailed", "bypassSafe", "bypassCritical", "faultStanding", "hello", "firmwareAlarm"]

# . short, - long
CHIME_PATTERNS = {
    "portalUp": ".", "accepted": "..", "failed": "-", "portalDown": "--",
    "pinReset": "...", "apFailed": "-.-", "bypassSafe": "..-", "bypassCritical": "---",
    "faultStanding": "-.", "hello": ".-.", "firmwareAlarm": "-..-",
}

FEATURES = ["chimes", "acks", "bypass", "faults", "critical", "firmware", "quiet", "portal"]
MUTABLE_FEATURES = FEATURES[:6]

# As in Features.cpp: key -> (min, max, unit)
FEATURE_KEYS = {
    "bypass":   {"intervalMin": (1, 240, "min")},
    "faults":   {"intervalMin": (1, 720, "min")},
    "critical": {"intervalS": (10, 600, "s"), "lateIntervalMin": (1, 60, "min"),
                 "urgentRepeats": (1, 100, "")},
    "quiet":    {"fromHour": (0, 23, "h"), "toHour": (0, 23, "h"),
                 "acks": (0, 1, "")},
    "portal":   {"timeoutMin": (1, 120, "min")},
}

from .texts import ERRORS, ERROR_NONE, ERROR_USAGE  # noqa: E402


def explain(error) -> str:
    if not error:
        return ERROR_NONE
    if error.startswith("usage: "):
        return ERROR_USAGE.format(usage=error)
    return ERRORS.get(error, error)


SECRET_COMMANDS = {"wifi"}


def masked(line: str) -> str:
    head, _, rest = line.partition(" ") if line.startswith("@") else ("", "", line)
    words = rest.split(" ")
    if words and words[0].lower() in SECRET_COMMANDS and len(words) > 1 and words[1].lower() not in ("clear", "default"):
        words[1:] = ["********"]
    return (head + " " if head else "") + " ".join(words)


SETTINGS_KEYS = {
    "reservePct": (5, 40, "%"), "storagePct": (40, 80, "%"),
    "manualDailyAh": (0, 100, "Ah/day start value, 0 = none"), "bpCutoffV": (10.0, 12.5, "V"),
}
