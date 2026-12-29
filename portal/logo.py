#!/usr/bin/env python3
"""Draws the T4rry logo and the icons; `make page` and page-dev run it.

    ./portal/logo.py             then render icon.png (192 px) from icon.svg
"""

import math
import pathlib
import re

HERE = pathlib.Path(__file__).resolve().parent
STILL = HERE.parent / "documentation" / "logo"

# Width profile: (position 0..1, width).

VAN = [
    ("M99 728 C112 715 132 701 149 690.5 C156 686.5 161 686 169 686 L222 687",
     [(0, 5), (.3, 12), (.6, 11), (1, .5)]),
    ("M177 676 L252 615 C258 610.5 264 606 274 604.5 C284 603 296 603 306 603 L%d 603",
     [(0, 4), (.12, 11), (.25, 12), (1, .5)]),
    ("M262 652 L279 634 C284 629 288 627.5 296 627.5 L%d 627.5",
     [(0, 1), (.12, 6), (1, .5)]),
    ("M97 742 L97 768 C97 776 91 776 91.5 783 C92 797 101 811 116 818",
     [(0, 8), (.4, 8), (.65, 8), (1, 1)]),
    ("M160 800 C160 774 180 757 205 757 C230 757 250 774 250 800",
     [(0, 2), (.35, 9), (.65, 9), (1, 2)]),
]
BOX = (-4, -4, 382, 150)
LAMP = [(112, 730), (137, 730), (134.5, 751), (110, 751)]

STEM = [(0, 12), (1, 12)]
ARM = [(0, 6), (.4, 11), (1, 10)]
# pen path, [(centreline, widths)], in writing order
PEN = [
    ("M0 -60 C4 -72 13 -76 28 -76 L112 -76",
     [("M0 -60 C4 -72 13 -76 28 -76 L112 -76", [(0, 5), (.25, 12), (.8, 12), (1, 9)])]),
    ("M62 -76 L62 0", [("M62 -76 L62 0", STEM)]),
    ("M134 -74 L104 -38 C91 -22 94 -17 106 -17 L190 -17",
     [("M134 -74 L100 -33 C91 -22 94 -17 106 -17 L190 -17", [(0, 11), (.4, 11), (.85, 11.5), (1, 10)])]),
    ("M152 -46 L152 5", [("M152 -46 L152 5", STEM)]),
    ("M192 -48 L192 0", [("M192 -48 L192 0", STEM)]),
    ("M191 -14 C199 -34 211 -42 230 -42 L250 -42 C257 -42 256 -40 254 -34 L254 0",
     [("M191 -14 C199 -34 211 -42 230 -42 L260 -42", ARM), ("M254 -46.8 L254 0", STEM)]),
    ("M253 -14 C261 -34 273 -42 292 -42 L312 -42 C319 -42 318 -40 316 -34 L316 -22"
          " C316 -9 322 -5.5 334 -5.5 L342 -5.5 C360 -5.5 372 -15 372 -31 L372 -48",
     [("M253 -14 C261 -34 273 -42 292 -42 L322 -42", ARM),
      ("M316 -46.8 L316 -22 C316 -9 322 -5.5 334 -5.5 L342 -5.5 C360 -5.5 372 -15 372 -31 L372 -48",
       [(0, 12), (.35, 11.5), (.62, 9.5), (.8, 11.5), (1, 12)])]),
    ("M372 -36 L372 2 C372 19 361 25 342 25 L150 25",
     [("M372 -36 L372 2 C372 19 361 25 342 25 L150 25", [(0, 12), (.35, 12.5), (.52, 10.5), (1, .4)])]),
]

TIP_LAYERS, TIP_GAP, TIP_DASH = 5, 1.7, 12   # soften the pen tip

# Seconds.
TIMES = {
    "pen_start": 1.2,
    "pen_speed": 250,     # px/s
    "pen_lifts": [0.09, 0.1, 0.08, 0.08, 0.02, 0.02, 0],  # before strokes 2 to 8
    "van_start": 0.2,
    "van_time": 2.9,
    "text_start": 4.05,
    "text_time": 1.0,
    "light_delay": 0.15,  # after the last stroke, dark mode only
    "light_time": 1.1,
    "hold_light": 0.55,   # last stroke to shrinking, light mode
    "hold_dark": 1.75,    # same, dark mode
    "shrink_time": 1.5,
    "melt_delay": 1.05,   # after shrinking starts
    "melt_time": 1.3,
    "status_delay": 1.9,  # after shrinking starts
    "status_time": 0.8,
}

GREEN, DARK = "#0d6b62", "#0f1716"


def sample(path, n=60):
    out, cur = [], None
    for cmd, args in re.findall(r"([MLC])([^MLC]*)", path):
        v = [float(x) for x in args.split()]
        if cmd == "M":
            cur = (v[0], v[1])
            out.append(cur)
            continue
        for i in range(0, len(v), 2 if cmd == "L" else 6):
            if cmd == "L":
                ctrl = [cur, (v[i], v[i + 1])]
            else:
                ctrl = [cur] + [(v[i + j], v[i + j + 1]) for j in (0, 2, 4)]
            for j in range(1, n + 1):
                u, w = j / n, 1 - j / n
                f = (w, u) if cmd == "L" else (w**3, 3 * w * w * u, 3 * w * u * u, u**3)
                out.append(tuple(sum(a * p[q] for a, p in zip(f, ctrl)) for q in (0, 1)))
            cur = ctrl[-1]
    return out


def resample(pts, m):
    """m + 1 evenly spaced points, and the length"""
    at = [0]
    for a, b in zip(pts, pts[1:]):
        at.append(at[-1] + math.dist(a, b))
    out, j = [], 0
    for k in range(m + 1):
        s = at[-1] * k / m
        while j < len(at) - 2 and at[j + 1] < s:
            j += 1
        u = (s - at[j]) / ((at[j + 1] - at[j]) or 1)
        a, b = pts[j], pts[j + 1]
        out.append((a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u))
    return out, at[-1]


def ease(u):
    return u * u * (3 - 2 * u)


def width(prof, t):
    for (a, x), (b, y) in zip(prof, prof[1:]):
        if t <= b:
            return x + (y - x) * ease((t - a) / (b - a))
    return prof[-1][1]


def fmt(p):
    return "%.1f %.1f" % p


def smooth(q):
    out = ""
    for i in range(len(q) - 1):
        p0, p1, p2, p3 = q[max(i - 1, 0)], q[i], q[i + 1], q[min(i + 2, len(q) - 1)]
        out += "C" + " ".join(fmt(p) for p in (
            (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6),
            (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6), p2))
    return out


def rel(path):
    out, cur = "", (0, 0)
    for cmd, args in re.findall(r"([MCLZ])([^MCLZ]*)", path):
        v, n = [float(x) for x in args.split()], []
        for i in range(0, len(v), 2):
            n += [round(v[i] - cur[0], 1), round(v[i + 1] - cur[1], 1)]
        if v:
            cur = (round(cur[0] + n[-2], 1), round(cur[1] + n[-1], 1))
        out += cmd.lower()
        for i, x in enumerate(n):
            s = "%g" % x
            if abs(x) < 1:
                s = s.replace("0.", ".", 1)
            out += s if i == 0 or s[0] == "-" else " " + s
    return out


def outline(path, prof, tf, m):
    q, _ = resample(sample(path), m)
    left, right = [], []
    for i, p in enumerate(q):
        a, b = q[max(i - 1, 0)], q[min(i + 1, m)]
        h = math.dist(a, b) or 1
        nx, ny = (b[1] - a[1]) / h, -(b[0] - a[0]) / h
        w = width(prof, i / m) / 2
        left.append(tf((p[0] + nx * w, p[1] + ny * w)))
        right.append(tf((p[0] - nx * w, p[1] - ny * w)))
    right.reverse()
    return rel("M" + fmt(left[0]) + smooth(left) + "L" + fmt(right[0]) + smooth(right) + "Z")


def van_paths(tf, w, roof, m):
    out = []
    for path, prof in VAN:
        if "%d" in path:
            path = path % (roof if "603" in path else roof - 6)
        out.append(outline(path, [(a, b * w) for a, b in prof], tf, m))
    return out


def lamp_path(tf):
    return "M" + "L".join(fmt(tf(p)) for p in LAMP) + "Z"


def hand_speed(q, last):
    n = len(q) - 1
    head = [math.atan2(b[1] - a[1], b[0] - a[0]) for a, b in zip(q, q[1:])]
    v = []
    for i in range(n):
        turn = abs(math.remainder(head[min(i + 3, n - 1)] - head[max(i - 3, 0)], 2 * math.pi))
        u = i / (n - 1)
        x = max(.42, 1.25 / (1 + 1.1 * turn)) * min(1, .5 + u * 3.2)
        v.append(x * max(.2, math.sqrt(min(1, 2 * (1 - u)))) if last else x * min(1, .5 + (1 - u) * 3.2))
    return [sum(v[max(0, i - 3):i + 4]) / len(v[max(0, i - 3):i + 4]) for i in range(n)]


def van_tf(p):
    return (p[0] - 91) * .6 + 2, (p[1] - 603) * .6 + 2


def pen_tf(p):
    return 128 + (p[0] - p[1] * .42) * .62, 122 + p[1] * .62


def letter(shapes):
    """WebKit clips to a single path without a mask buffer."""
    return '<path d="%s"/>' % "".join(outline(d, prof, pen_tf, 28 if "C" in d else 4).replace("m", "M", 1)
                                      for d, prof in shapes)


def van():
    return "".join('<path d="%s"/>' % p for p in van_paths(van_tf, .75, 640, 26))


def svg(attrs, body):
    return ('<svg xmlns="http://www.w3.org/2000/svg" %sviewBox="%d %d %d %d">\n'
            '<!-- Generated by portal/logo.py. -->\n%s</svg>\n') % ((attrs,) + BOX + (body,))


def layer(x0, y0, x1, y1, body):
    x, y, w, h = BOX
    return '<svg viewBox="%.0f %.0f %.0f %.0f" style="left:%.2f%%;top:%.2f%%;width:%.2f%%">%s</svg>\n' % (
        x0, y0, x1 - x0, y1 - y0, (x0 - x) / w * 100, (y0 - y) / h * 100, (x1 - x0) / w * 100, body)


def housing():
    return '<path class="lg-lamp" d="%s"/>\n' % lamp_path(van_tf)


def lamp(light_at):
    corners = [van_tf(p) for p in LAMP]
    cx, cy = (sum(p[i] for p in corners) / 4 for i in (0, 1))
    return ('<circle class="lg-halo" cx="%.0f" cy="%.0f" r="34" fill="url(#lgh)" style="--t:%.2fs"/>\n' % (cx, cy, light_at),
            '<path class="lg-light" d="%s" style="--t:%.2fs"/>\n' % (lamp_path(van_tf), light_at))


def logo():
    halo, light = lamp(0)
    glow = ('<defs><radialGradient id="lgh"><stop stop-color="#ffc67a" stop-opacity=".8"/>'
            '<stop offset=".35" stop-color="#ffb45e" stop-opacity=".3"/>'
            '<stop offset="1" stop-color="#ffb45e" stop-opacity="0"/></radialGradient></defs>\n')
    return svg('class="logo" role="img" aria-label="T4rry" ',
               glow + halo + van() + "".join(letter(shapes) for _, shapes in PEN) + "\n" + housing() + light)


def drawing():
    out, t, speed = "", TIMES["pen_start"], TIMES["pen_speed"]
    for i, ((path, shapes), lift) in enumerate(zip(PEN, [0] + TIMES["pen_lifts"])):
        t += lift
        pts = [pen_tf(p) for p in sample(path)]
        m = max(10, int(resample(pts, 4)[1] / 2.5))
        q, length = resample(pts, m)
        v = hand_speed(q, i == len(PEN) - 1)
        step, tail = length / m, TIP_LAYERS * TIP_GAP + 1
        time = [0]
        for x in v:
            time.append(time[-1] + step / (speed * x))
        fade = tail / (speed * v[-1])
        time.append(time[-1] + fade)
        dist = [j * step for j in range(m + 1)] + [length + tail]
        dur, total = time[-1], dist[-1]
        easing = ",".join("%.3f %.1f%%" % (dist[j] / total, time[j] / dur * 100)
                          for j in sorted({*range(0, m + 1, 4), m, m + 1}))

        tip, covered = "", 0
        for j in range(TIP_LAYERS):
            c = ease((j + 1) / TIP_LAYERS)
            alpha = (c - covered) / (1 - covered) if j < TIP_LAYERS - 1 else 1
            covered = c
            # Only the last layer is the whole line: stacked edges look bold.
            dash = total if j == TIP_LAYERS - 1 else TIP_DASH
            tip += ('<use class="lg-pen" href="#lgp%d" stroke-opacity="%.2f" stroke-dasharray="%.1f %.0f" '
                    'style="--o:%.1fpx;--z:%.1fpx"/>') % (
                        i, alpha, dash, 3 * total, dash + .5 + j * TIP_GAP, dash + j * TIP_GAP - total)
        x0, y0 = (math.floor(min(p[k] for p in q)) - 12 for k in (0, 1))
        x1, y1 = (math.ceil(max(p[k] for p in q)) + 12 for k in (0, 1))
        out += layer(x0, y0, x1, y1, (
            '<defs><path id="lgp%d" d="%s"/><clipPath id="lgc%d">%s</clipPath></defs>'
            '<g clip-path="url(#lgc%d)" style="--t:%.2fs;--d:%.2fs;--f:linear(%s)">%s</g>') % (
                i, rel("M" + "L".join(fmt(p) for p in q)), i, letter(shapes), i, t, dur, easing, tip))
        t += dur - fade * .8

    # .lg-back moves the van back by what .lg-wipe moves on.
    slope, soft = .22, 110
    norm = math.hypot(1, slope)
    edge = min((x - slope * y) / norm for x, y in ((10, 142), (332, 0))) - soft - 4
    way = (332 / norm + 4 - edge) * norm
    x, y, w, h = BOX
    wide = way + 30 + w
    length = (wide + h * slope) / norm
    middle = (x + w - wide / 2 - slope * (y + h / 2)) / norm
    stops = ",".join("rgba(0,0,0,%.2f) %.1f%%" % (1 - ease(i / 8), 50 + (edge + soft * i / 8 - middle) / length * 100)
                     for i in range(9))
    out += ('<div class="lg-wipe" style="left:%.2f%%;--edge:linear-gradient(%.1fdeg,%s);--way:%.2f%%;--t:%.2fs;--d:%.2fs">'
            '<div class="lg-back" style="width:%.2f%%;--way:%.2f%%">%s</div></div>\n') % (
                (w - wide) / w * 100, 90 - math.degrees(math.atan(slope)), stops, way / wide * 100, TIMES["van_start"], TIMES["van_time"],
                w / wide * 100, -way / w * 100, svg('class="logo" ', van() + housing()))

    halo, light = lamp(t + TIMES["light_delay"])
    out += layer(-18, 42, 62, 122, halo + light)
    return '<!-- Generated by portal/logo.py. -->\n<div class="draw">\n%s</div>\n' % out, t


def times_css(written):
    names = [k for k in TIMES if k.startswith(("text_", "shrink_", "melt_", "status_")) or k == "light_time"]
    return ("/* Generated by portal/logo.py from TIMES. */\n\n"
            ".wrap {\n  --go: %.2fs;\n%s}\n"
            "@media (prefers-color-scheme: dark) {\n  .wrap { --go: %.2fs; }\n}\n") % (
                written + TIMES["hold_light"],
                "".join("  --%s: %gs;\n" % (k.replace("_", "-"), TIMES[k]) for k in names),
                written + TIMES["hold_dark"])


def page_files():
    draw, written = drawing()
    return {"logo.svg": logo(), "logo-draw.html": draw, "css/logo-times.css": times_css(written),
            "icon-tab.svg": icon(True)}


def still(colour):
    return svg("", '<g fill="%s">%s%s<path d="%s"/></g>\n' % (
        colour, van(), "".join(letter(shapes) for _, shapes in PEN), lamp_path(van_tf)))


def icon(tab):
    def tf(p):
        return (p[0] - 91) * .63 + 25, (p[1] - 603) * .63 + 29

    lines = "".join('<path d="%s"/>' % p for p in van_paths(tf, 1.25, 358, 10 if tab else 24))
    style = ("<style>@media(prefers-color-scheme:dark){rect{fill:%s}g{fill:#f1f4f3}.l{fill:#8fb0ff}}</style>\n" % DARK
             if tab else "")
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 192 192">\n<!-- Generated by portal/logo.py. -->\n'
            '%s<rect width="192" height="192"%s fill="%s"/>\n<g fill="#fff">%s<path class="l" d="%s"/></g>\n</svg>\n') % (
                style, ' rx="40"' if tab else "", GREEN, lines, lamp_path(tf))


def write():
    files = {HERE / name: text for name, text in page_files().items()}
    files[HERE / "icon.svg"] = icon(False)
    files[STILL / "t4rry-petrol.svg"] = still(GREEN)
    files[STILL / "t4rry-white.svg"] = still("#fff")
    for path, text in files.items():
        if not path.exists() or path.read_text(encoding="utf-8") != text:
            path.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    write()
