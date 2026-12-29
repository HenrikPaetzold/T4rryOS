#!/usr/bin/env python3
"""Silkscreen that is not published: signature and dedication, in hardware/private/.

    private_print.py take BOARD    move it out of the board file
    private_print.py merge BOARD   copy the project to build/ and put it back in
"""

import pathlib
import re
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PRIVATE = re.compile(r"^\t\(gr_poly\n.*?^\t\)\n|^\t\(gr_text \"(?:Designed by|BESONDERER DANK).*?^\t\)\n", re.M | re.S)
MARK = "\t(gr_text"


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("take", "merge"):
        sys.exit(__doc__)
    name = "hardware" + sys.argv[2]
    folder = ROOT / "hardware" / name / "pcb"
    board = folder / (name + ".kicad_pcb")
    store = ROOT / "hardware" / "private" / (name + ".txt")
    text = board.read_text(encoding="utf-8")
    if sys.argv[1] == "take":
        if list(folder.glob("~*.lck")):
            sys.exit("%s is open in KiCad" % name)
        found = PRIVATE.findall(text)
        if not found:
            sys.exit("nothing to take")
        store.parent.mkdir(exist_ok=True)
        old = store.read_text(encoding="utf-8") if store.exists() else ""
        store.write_text(old + "".join(f for f in found if f not in old), encoding="utf-8")
        board.write_text(PRIVATE.sub("", text), encoding="utf-8")
        return
    out = ROOT / "build" / name
    shutil.rmtree(out, ignore_errors=True)
    shutil.copytree(folder, out, ignore=shutil.ignore_patterns("fab", "*.kicad_prl", "*.lck", "*-backups", ".history"))
    if store.exists():
        at = text.index(MARK)
        text = text[:at] + store.read_text(encoding="utf-8") + text[at:]
        (out / board.name).write_text(text, encoding="utf-8")
    else:
        print("no hardware/private/%s: board without signature" % store.name)


if __name__ == "__main__":
    main()
