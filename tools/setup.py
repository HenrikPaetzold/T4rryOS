#!/usr/bin/env python3
"""make setup: writes t4rryos.conf."""

import secrets
import sys

import config

ALPHABET = "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789"


def ask(field, current, default):
    check, question = config.FIELDS[field]
    password = field == ("wifi", "password")
    fresh = password and current == default
    while True:
        v = input("%s [%s]: " % (question, "random" if fresh else "keep" if password else current)).strip()
        if not v:
            v = "".join(secrets.choice(ALPHABET) for _ in range(12)) if fresh else current
        elif field == ("device", "subtitle") and v == "-":
            v = ""
        try:
            check(v)
            return v
        except ValueError as e:
            print("  %s" % e)


def main():
    path = config.conf_path()
    current, default = config.read(path), config.read(config.EXAMPLE)
    print("Enter keeps the value in brackets, - clears the subtitle.\n")
    try:
        values = {}
        for f in config.FIELDS:
            hidden = f[0] in ("io", "adapters") and values["board", "version"] == "1"
            values[f] = "none" if hidden else ask(f, current[f], default[f])
    except (EOFError, KeyboardInterrupt):
        sys.exit("\nnothing written")
    out, section = [], None
    for (s, k), v in values.items():
        if s != section:
            out.append("%s[%s]" % ("\n" if section else "", s))
            section = s
        out.append("%s = %s" % (k, v))
    path.write_text("\n".join(out) + "\n", encoding="utf-8")
    path.chmod(0o600)
    print("\n%s written. Next: make upload" % path.name)


if __name__ == "__main__":
    main()
