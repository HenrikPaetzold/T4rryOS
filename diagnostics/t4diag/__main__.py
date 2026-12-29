from __future__ import annotations

import argparse
import json
import sys

from . import __version__, CODENAME


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="t4rry-diag", description="T4rry Life Support diagnostics console")
    ap.add_argument("--port", help="serial port; default: the first Raspberry Pi port found")
    ap.add_argument("--demo", nargs="?", const="normal", metavar="SCENARIO",
                    help="a simulated device (scenarios as make page-dev: normal, critical, bypass, ...)")
    ap.add_argument("--virtual", nargs="?", const="normal", metavar="SCENARIO",
                    help="the simulated device behind a real serial port (pty; macOS, Linux): "
                         "tests the whole serial and update path without a Pico")
    ap.add_argument("--no-splash", action="store_true", help="skip the start screen")
    ap.add_argument("--doctor", action="store_true", help="check dependencies and tools, print fixes")
    ap.add_argument("--list-ports", action="store_true", help="list Raspberry Pi serial ports")
    ap.add_argument("--exec", metavar="COMMAND", help="send one command, print the JSON answer, exit")
    ap.add_argument("--export-diag", nargs="?", const="", metavar="PATH",
                    help="write the diagnostic CSV (default: diagnostics/exports/), print its path, exit")
    ap.add_argument("--bench", action="store_true",
                    help="L2 bench checks (test-plan.md) against the Pico alone, report in diagnostics/exports/")
    ap.add_argument("--guide", choices=["board", "board2", "van"],
                    help="guided checks with prompts: hardware1 or hardware2 on the bench, or installed")
    ap.add_argument("--wipe", action="store_true", help="--bench: end with the factory reset (T3.41)")
    ap.add_argument("--night", type=float, metavar="HOURS",
                    help="night run: portal and console polling for HOURS (T3.17, T3.18)")
    ap.add_argument("--soak", type=float, default=0, metavar="MIN", help="--bench: poll for MIN minutes (T2.4)")
    ap.add_argument("--faults", metavar="UF2", help="--bench: the test build (make faults): T3 fault rows")
    ap.add_argument("--image", metavar="UF2", help="--bench: image for the update checks; default: newest build")
    ap.add_argument("--force", action="store_true", help="--bench: run although a battery is read")
    ap.add_argument("--allow-data-loss", action="store_true",
                    help="let an update go ahead although it would lose trip, settings or counter")
    ap.add_argument("--version", action="version", version='t4diag %s "%s"' % (__version__, CODENAME))
    a = ap.parse_args(argv)

    if a.doctor:
        from . import doctor
        return doctor.main()

    if a.list_ports:
        from .transport import list_ports
        for dev, desc in list_ports():
            print("%s  %s" % (dev, desc))
        return 0

    if a.export_diag is not None:
        import pathlib
        from .export import write_diag
        from .link import Link
        link = Link(port=a.port, demo=a.demo, virtual=a.virtual)
        if not link.connect():
            print("No device: %s" % link.last_error, file=sys.stderr)
            return 2
        try:
            path, n = write_diag(link, pathlib.Path(a.export_diag) if a.export_diag else None)
        except Exception as e:  # noqa: BLE001
            print("diag: %s" % e, file=sys.stderr)
            return 1
        finally:
            link.shutdown()
        print("%s  (%d records)" % (path, n))
        return 0

    if a.guide:
        from . import guide
        from .link import Link
        link = Link(port=a.port, demo=a.demo, virtual=a.virtual)
        try:
            return guide.run(link, a.guide)
        finally:
            link.shutdown()

    if a.night:
        from . import night
        from .bench import fresh_input
        from .link import Link
        link = Link(port=a.port, demo=a.demo, virtual=a.virtual)
        try:
            return night.run(link, a.night, answer=fresh_input if sys.stdin.isatty() else None)
        finally:
            link.shutdown()

    if a.bench:
        from . import bench, firmware
        from .bench import fresh_input
        from .link import Link
        imgs = [a.image] if a.image else firmware.image_candidates()[:1]
        image = firmware.read_image(imgs[0]) if imgs else None
        link = Link(port=a.port, demo=a.demo, virtual=a.virtual)
        try:
            return bench.run(link, image, a.wipe, a.soak, a.force,
                             answer=fresh_input if sys.stdin.isatty() else None,
                             faults=firmware.read_image(a.faults) if a.faults else None)
        finally:
            link.shutdown()

    if a.exec:
        from .link import Link
        link = Link(port=a.port, demo=a.demo, virtual=a.virtual)
        if not link.connect():
            print("No device: %s" % link.last_error, file=sys.stderr)
            return 2
        r = link.request(a.exec, timeout=10.0)
        out = dict(ok=r.ok, **r.data)
        if r.items:
            out["items"] = r.items
        if not r.ok:
            out.update(code=r.code, error=r.error)
        print(json.dumps(out, indent=2))
        link.shutdown()
        return 0 if r.ok else 1

    try:
        from .app import run
    except ImportError as e:
        print("Missing dependency: %s\nStart through diagnostics/t4rry-diag (it installs them), or run --doctor."
              % e, file=sys.stderr)
        return 2
    try:
        run(port=a.port, demo=a.demo, splash=not a.no_splash, allow_data_loss=a.allow_data_loss,
            virtual=a.virtual)
    except Exception as e:
        if e.__class__.__name__ == "Unsupported":
            print(e, file=sys.stderr)
            return 2
        raise
    return 0


if __name__ == "__main__":
    sys.exit(main())
