"""Firmware images and the update procedure.

Refused: an image that reaches into the filesystem region ("info"), or one with another layout
stamp (T4LAYOUT, tasks/FlashFiles.cpp). Changed diagnostic records only warn.
"""

from __future__ import annotations

import os
import pathlib
import shutil
import string
import struct
import subprocess
import sys
import time
from dataclasses import dataclass, field
from typing import Callable, Dict, List, Optional, Tuple

UF2_MAGIC0 = 0x0A324655
UF2_MAGIC1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_NOT_MAIN_FLASH = 0x1
FAMILY_RP2350_ARM_S = 0xE48BFF59
# RP2350-E10 workaround block at 0x10FFFF00, not program data
FAMILY_ABSOLUTE = 0xE48BFF57

STAMP_MARKER = b"T4LAYOUT"
STAMP_FORMAT = "<8sIHHIHIHIHIHIH"
REVISION_MARKER = b"T4REV:"
BOARD_MARKER = b"T4BOARD:"

ROOT = pathlib.Path(__file__).resolve().parents[2]


@dataclass
class Image:
    path: pathlib.Path
    blocks: int
    program: Tuple[int, int]               # [start, end) of the program blocks
    families: Dict[int, int]
    layout: Optional[str]                  # as "info" sends it
    revision: Optional[str]
    other_writes: List[Tuple[int, int]] = field(default_factory=list)
    board: Optional[int] = None            # 1 = hardware1

    @property
    def size_kb(self) -> float:
        return (self.program[1] - self.program[0]) / 1024.0


class ImageError(Exception):
    pass


def layout_text(stamp: tuple) -> str:
    """As EventLog::layoutText()."""
    (_m, cfg, sset, slearn, soc, ssoc, log, slog, meta, smeta, diag, sdiag, dsum, sdsum) = stamp
    return ("cfg=%08x/%u/%u soc=%08x/%u log=%08x/%u meta=%08x/%u diag=%08x/%u dsum=%08x/%u"
            % (cfg, sset, slearn, soc, ssoc, log, slog, meta, smeta, diag, sdiag, dsum, sdsum))


def stamp_bytes(layout: str) -> bytes:
    values = []
    for token in layout.split():
        parts = token.split("=", 1)[1].split("/")
        values.append(int(parts[0], 16))
        values += [int(p) for p in parts[1:]]
    return struct.pack(STAMP_FORMAT, STAMP_MARKER, *values)


def read_image(path) -> Image:
    path = pathlib.Path(path)
    data = path.read_bytes()
    if len(data) == 0 or len(data) % 512:
        raise ImageError("%s is not a UF2 file (%d bytes, not a multiple of 512)" % (path.name, len(data)))
    payload: Dict[int, bytes] = {}
    families: Dict[int, int] = {}
    others = []
    for off in range(0, len(data), 512):
        m0, m1, flags, addr, size, _no, _n, fam = struct.unpack_from("<IIIIIIII", data, off)
        (end_magic,) = struct.unpack_from("<I", data, off + 508)
        if m0 != UF2_MAGIC0 or m1 != UF2_MAGIC1 or end_magic != UF2_MAGIC_END:
            raise ImageError("%s: invalid UF2 block at byte offset %d" % (path.name, off))
        if flags & UF2_FLAG_NOT_MAIN_FLASH:
            continue
        families[fam] = families.get(fam, 0) + 1
        if fam == FAMILY_ABSOLUTE:
            others.append((addr, addr + size))
            continue
        payload[addr] = data[off + 32: off + 32 + size]
    if not payload:
        raise ImageError("%s contains no program blocks" % path.name)
    start = min(payload)
    end = max(a + len(p) for a, p in payload.items())
    flat = bytearray(end - start)
    for a, p in payload.items():
        flat[a - start: a - start + len(p)] = p

    layout = None
    i = flat.find(STAMP_MARKER)
    if i >= 0 and i + struct.calcsize(STAMP_FORMAT) <= len(flat):
        layout = layout_text(struct.unpack_from(STAMP_FORMAT, flat, i))
    revision = None
    j = flat.find(REVISION_MARKER)
    if j >= 0:
        k = flat.find(b"\0", j)
        revision = flat[j + len(REVISION_MARKER): k].decode("ascii", "replace")
    b = flat.find(BOARD_MARKER) + len(BOARD_MARKER)
    board = flat[b] - ord("0") if b >= len(BOARD_MARKER) and b < len(flat) else None
    return Image(path, len(data) // 512, (start, end), families, layout, revision, others, board)


STORE_MEANING = {
    "cfg": "settings in /config.bin: trip, reserve, storage target, PIN, chime features",
    "learned": "history in /config.bin: daily consumption, unseen-loss samples, last full sync",
    "soc": "counter in /soc.bin: state of charge and sync (back after the next full charge)",
    "log": "fault log records",
    "meta": "fault log index (the log would start empty)",
}


def parse_layout(text: str) -> Dict[str, str]:
    """'cfg=43464732/56/96 soc=...' -> {'cfg': '43464732/56', 'learned': '96', ...}"""
    out = {}
    for token in (text or "").split():
        key, _, value = token.partition("=")
        if key == "cfg":
            parts = value.split("/")
            if len(parts) == 3:
                out["cfg"] = parts[0] + "/" + parts[1]
                out["learned"] = parts[0] + "/" + parts[2]
                continue
        out[key] = value
    return out


def layout_losses(device_layout: Optional[str], image_layout: Optional[str]) -> List[str]:
    if not device_layout or not image_layout:
        return ["compatibility unknown: no layout stamp on the "
                + ("device" if not device_layout else "image")]
    dev, img = parse_layout(device_layout), parse_layout(image_layout)
    return [STORE_MEANING.get(k, k) for k in ("cfg", "learned", "soc", "log", "meta")
            if dev.get(k) != img.get(k)]


def layout_warnings(device_layout: Optional[str], image_layout: Optional[str]) -> List[str]:
    """They start empty; the update goes ahead."""
    dev, img = parse_layout(device_layout), parse_layout(image_layout)
    if any(k in dev and dev.get(k) != img.get(k) for k in ("diag", "dsum")):
        return ["Diagnostic records start empty: export them first (Faults > Export diagnostics)"]
    return []


def parse_region(text: Optional[str]) -> Optional[Tuple[int, int]]:
    try:
        a, b = (text or "").split("-")
        return int(a, 16), int(b, 16)
    except ValueError:
        return None


def overlaps(a: Tuple[int, int], b: Tuple[int, int]) -> bool:
    return a[0] < b[1] and b[0] < a[1]


@dataclass
class Check:
    ok: bool
    lines: List[Tuple[str, str]]          # (level, text)
    losses: List[str]


def preflight(image: Image, info: Optional[dict]) -> Check:
    lines: List[Tuple[str, str]] = []
    ok = True
    lines.append(("info", "Image %s: %d UF2 blocks, %.0f KB program at 0x%08x-0x%08x"
                  % (image.path.name, image.blocks, image.size_kb, image.program[0], image.program[1])))
    lines.append(("info", "Image: T4rryOS %s" % (image.revision or "(not tagged)")))
    if FAMILY_RP2350_ARM_S not in image.families:
        lines.append(("bad", "Not an RP2350 image (no family 0xE48BFF59 blocks)"))
        ok = False

    if info is None:
        lines.append(("bad", "No answer to 'info': layout and filesystem cannot be checked, "
                             "the counter cannot be saved"))
        return Check(False, lines, ["compatibility unknown: no device"])

    lines.append(("info", "Device: T4rryOS %s" % info.get("firmware", "unknown")))
    region = parse_region(info.get("fsRegion"))
    if region is None:
        lines.append(("bad", "Device reports no filesystem region (firmware before 'fsRegion')"))
        ok = False
    elif overlaps(image.program, region):
        lines.append(("bad", "Image overlaps the filesystem at 0x%08x-0x%08x: stored data would be erased" % region))
        ok = False
    else:
        lines.append(("ok", "Filesystem 0x%08x-0x%08x not touched (image ends at 0x%08x)"
                      % (region[0], region[1], image.program[1])))
    for a, b in image.other_writes:
        if region and overlaps((a, b), region):
            lines.append(("bad", "Block at 0x%08x lies inside the filesystem" % a))
            ok = False
        else:
            lines.append(("info", "RP2350-E10 block at 0x%08x: outside the filesystem, no program data" % a))

    losses = layout_losses(info.get("layout"), image.layout)
    if losses:
        ok = False
        for what in losses:
            lines.append(("bad", "Would be lost: " + what))
    else:
        lines.append(("ok", "File formats match: settings, history, counter and fault log carry over"))
    for what in layout_warnings(info.get("layout"), image.layout):
        lines.append(("warn", what))
    running = info.get("boardRev", 1)
    if image.board and image.board != running:
        lines.append(("warn", "Image is for hardware%d, the device runs one for hardware%d" % (image.board, running)))
    if image.revision and image.revision == info.get("firmware"):
        lines.append(("warn", "Image is the revision already running (%s)" % image.revision))
    return Check(ok, lines, losses)


def _candidates() -> List[pathlib.Path]:
    if sys.platform == "win32":
        return [pathlib.Path("%s:\\" % d) for d in string.ascii_uppercase]
    roots = [pathlib.Path("/Volumes")] if sys.platform == "darwin" else []
    user = os.environ.get("USER", "")
    roots += [pathlib.Path("/media") / user, pathlib.Path("/run/media") / user,
              pathlib.Path("/media"), pathlib.Path("/mnt")]
    out = []
    for r in roots:
        try:
            out += [p for p in r.iterdir() if p.is_dir()]
        except OSError:
            pass
    return out


def find_bootloader_drive(extra_roots=()) -> Optional[pathlib.Path]:
    extra = []
    for r in extra_roots:
        try:
            extra += [p for p in pathlib.Path(r).iterdir() if p.is_dir()]
        except OSError:
            pass
    for p in extra + _candidates():
        info = p / "INFO_UF2.TXT"
        try:
            if info.is_file() and "RP2350" in info.read_text(errors="replace"):
                return p
        except OSError:
            continue
    return None


# arduino-pico's own
PICOTOOL_GLOBS = ["Library/Arduino15/packages/rp2040/tools/pqt-picotool/*/picotool",
                  ".arduino15/packages/rp2040/tools/pqt-picotool/*/picotool"]


def picotool(home: Optional[pathlib.Path] = None) -> Optional[str]:
    """Also works when the boot drive never mounts."""
    found = shutil.which("picotool")
    if found:
        return found
    home = home or pathlib.Path.home()
    hits = sorted(p for g in PICOTOOL_GLOBS for p in home.glob(g))
    return str(hits[-1]) if hits else None


def image_candidates() -> List[pathlib.Path]:
    """Newest first."""
    found = list((ROOT / "flash").glob("*.uf2")) + list((ROOT / "diagnostics" / "firmware").glob("*.uf2"))
    return sorted(found, key=lambda p: p.stat().st_mtime, reverse=True)


def can_build() -> Optional[str]:
    """None when it can."""
    for tool in ("make", "arduino-cli", "git"):
        if not shutil.which(tool):
            return "%s is not installed" % tool
    if not (ROOT / "Makefile").is_file():
        return "no Makefile: the console is not inside the repository"
    return None


def build(log: Callable[[str], None]) -> bool:
    proc = subprocess.Popen(["make", "build"], cwd=ROOT, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    assert proc.stdout
    for line in proc.stdout:
        log(line.rstrip())
    return proc.wait() == 0


class FlashError(Exception):
    pass


def copy_to_drive(image: Image, drive: pathlib.Path, log: Callable[[str], None],
                  timeout: float = 60.0):
    log("Copying %s to %s" % (image.path.name, drive))
    try:
        shutil.copyfile(image.path, drive / image.path.name)
    except OSError as e:
        # The drive often vanishes before the copy returns.
        if (drive / "INFO_UF2.TXT").exists():
            raise FlashError("Copy to %s failed: %s" % (drive, e))
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if not (drive / "INFO_UF2.TXT").exists():
            log("Bootloader took the image; the device restarts")
            return
        time.sleep(0.5)
    raise FlashError("Boot drive %s still mounted after %.0f s: the image was not taken" % (drive, timeout))


def load_with_picotool(image: Image, log: Callable[[str], None]):
    tool = picotool()
    if not tool:
        raise FlashError("No RP2350 boot drive found and picotool is not installed")
    log("picotool load -x %s" % image.path)
    r = subprocess.run([tool, "load", "-x", str(image.path)], capture_output=True, text=True)
    for line in (r.stdout + r.stderr).splitlines():
        log(line)
    if r.returncode != 0:
        raise FlashError("picotool exited with code %d" % r.returncode)
