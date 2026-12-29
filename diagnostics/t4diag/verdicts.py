"""bad: act now; warn: look at it; ok: fine; info: a fact"""

from __future__ import annotations

from typing import List, Tuple

from . import texts
from .texts import VERDICT as V

REASONS = texts.REASONS


def verdicts(s: dict) -> List[Tuple[str, str]]:
    out: List[Tuple[str, str]] = []
    if s.get("chargeWhileCritical"):
        out.append(("bad", V["critical"].format(
            temp="%.1f" % s["tempC"] if s.get("tempC") is not None else "unknown")))
    if s.get("firmwareAlarm"):
        out.append(("bad", V["firmware"]))
    if not s.get("tempValid", True):
        out.append(("bad", V["sensor"]))
    if s.get("bypassClosed") and not s.get("chargeWhileCritical"):
        out.append(("warn", V["bypass"]))
    if s.get("bpWarning"):
        out.append(("warn", V["bp"].format(
            cutoff="%.1f" % s["bpCutoffV"] if s.get("bpCutoffV") is not None else "?")))
    if s.get("implausible"):
        out.append(("warn", V["implausible"]))
    if s.get("socValid") and s.get("socUnknown"):
        out.append(("warn", V["socUnknown"]))
    elif s.get("socValid") and (not s.get("synced") or s.get("stale")):
        out.append(("warn", V["estimated"]))
    if not s.get("socValid"):
        out.append(("info", V["noShunt"]))
    if not s.get("clockValid"):
        out.append(("warn", V["noClock"]))
    reason = s.get("blockReason", "none")
    if reason != "none" and reason in REASONS:
        out.append(("info", V["held"].format(reason=REASONS[reason])))
    if not any(level in ("bad", "warn") for level, _ in out):
        out.insert(0, ("ok", V["ok"]))
    return out


def charge_line(s: dict) -> str:
    if s.get("chargeEnabled"):
        cur = s.get("currentA")
        if cur is not None and cur > 0.5:
            return texts.CHARGE["charging"].format(a=cur)
        return texts.CHARGE["idle"]
    reason = s.get("blockReason", "none")
    if reason == "delay" and s.get("waitRemainingS"):
        return texts.CHARGE["delay"].format(s=s["waitRemainingS"])
    return texts.CHARGE["held"].format(reason=REASONS.get(reason, reason))


def splash_hint(ready: bool, waiting: bool, now: float) -> str:
    if int(now * 2) % 2:
        return ""
    if ready:
        return texts.SPLASH["ready"]
    return texts.SPLASH["waiting"] if waiting else ""
