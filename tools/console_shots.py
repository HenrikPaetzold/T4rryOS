#!/usr/bin/env python3
"""Console screenshots for the Serviceanleitung, headless against the demo device.
Textual's SVGs fetch Fira Code from a CDN; DejaVu Sans Mono ships with Typst.
"""

import asyncio
import pathlib
import re
import struct
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "diagnostics"))

from t4diag import firmware  # noqa: E402
from t4diag.app import Diag  # noqa: E402
from t4diag.fake import DEMO_LAYOUT  # noqa: E402

OUT = ROOT / "documentation" / "Serviceanleitung" / "assets"
SIZE = (126, 36)


def fix_font(svg: str) -> str:
    svg = re.sub(r"@font-face \{.*?\}\s*", "", svg, flags=re.S)
    svg = svg.replace("font-family: Fira Code, monospace", 'font-family: "DejaVu Sans Mono", monospace')
    return svg.replace("font-family: arial", 'font-family: "DejaVu Sans"')


def demo_image() -> pathlib.Path:
    payload = b"\x01" * 2048 + firmware.stamp_bytes(DEMO_LAYOUT) + b"T4REV:2be2498\0"
    blocks = [payload[i:i + 256].ljust(256, b"\0") for i in range(0, len(payload), 256)]
    out = b""
    for no, data in enumerate(blocks):
        out += struct.pack("<IIIIIIII", firmware.UF2_MAGIC0, firmware.UF2_MAGIC1, 0x2000,
                           0x10000000 + no * 256, 256, no, len(blocks), firmware.FAMILY_RP2350_ARM_S)
        out += data + b"\0" * 220 + struct.pack("<I", firmware.UF2_MAGIC_END)
    path = pathlib.Path(tempfile.mkdtemp()) / "t4rryos.ino.uf2"
    path.write_bytes(out)
    return path


async def shoot():
    OUT.mkdir(parents=True, exist_ok=True)

    def save(app, name):
        path = OUT / ("console-%s.svg" % name)
        app.save_screenshot(str(path))
        path.write_text(fix_font(path.read_text()))
        print("  " + str(path.relative_to(ROOT)))

    app = Diag(demo="bypass", splash=False)
    async with app.run_test(size=SIZE) as pilot:
        # The reader hands every line to the UI thread.
        while not app.link.connected:
            await pilot.pause(0.2)
        await asyncio.to_thread(app.link.request, "pin 4711")
        app._last_features = 0
        await pilot.pause(4.5)
        save(app, "overview")

        await pilot.press("f5")
        await pilot.pause(0.4)
        app.update_worker(firmware.read_image(demo_image()))
        for _ in range(60):
            await pilot.pause(0.5)
            if not app.updating:
                break
        await pilot.pause(1.0)
        save(app, "firmware")

if __name__ == "__main__":
    asyncio.run(shoot())
