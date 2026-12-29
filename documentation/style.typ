// Colours and shapes follow portal/css/theme.css.
// Paths are given as path("...") to resolve next to the calling part.

#let product = sys.inputs.title
#let wifi = (ssid: sys.inputs.ssid, password: sys.inputs.password, url: sys.inputs.url)
#let qr-code(name) = if sys.inputs.at(name) != "" { sys.inputs.at(name) }

#let bg      = rgb("#f2f4f4")
#let card    = white
#let ink     = rgb("#16211f")
#let mute    = rgb("#5d6b69")
#let line-c  = rgb("#d7dedd")
#let accent  = rgb("#0d6b62")
#let warn    = rgb("#8a6008")
#let warnbg  = rgb("#fbf0d8")
#let bad     = rgb("#a2382c")
#let badbg   = rgb("#fae2de")
#let chip    = rgb("#e4e9e8")
#let term-bg = rgb("#0e1714")
#let term-fg = rgb("#cfe8e0")

#let manual(title: none, footer: product, body) = {
  set document(title: title) if title != none
  set page(paper: "a4", fill: bg, margin: (x: 1.5cm, top: 1.3cm, bottom: 1.2cm),
    footer: context align(center, text(7pt, fill: mute, tracking: 0.1em,
      upper[#footer · Seite #counter(page).display()])))
  set text(font: "Avenir Next", size: 9.3pt, fill: ink, lang: "de")
  set par(leading: 0.62em, spacing: 0.9em)
  set list(marker: text(fill: accent)[•], spacing: 0.6em)
  set enum(numbering: n => text(fill: accent, weight: "bold")[#n.], spacing: 0.6em)
  set table(stroke: none, inset: (x: 0pt, y: 3.5pt))

  show raw: set text(font: "DejaVu Sans Mono", size: 7.8pt)
  show raw.where(block: false): it => box(fill: chip, radius: 2pt,
    inset: (x: 2.5pt), outset: (y: 2pt), it)
  show raw.where(block: true): it => block(width: 100%, fill: term-bg, radius: 5pt,
    inset: (x: 9pt, y: 7pt), text(fill: term-fg, it))

  show heading: set text(weight: "bold")
  show heading.where(level: 1): set text(26pt)
  // em of the body text (9.3pt)
  show heading.where(level: 1): set block(above: 8pt, below: 8.37pt)
  show heading.where(level: 2): set text(12.5pt)
  show heading.where(level: 2): set block(above: 12.09pt, below: 5.58pt)
  show heading.where(level: 3): set text(10pt)
  show heading.where(level: 3): set block(above: 9.3pt, below: 4.19pt)
  body
}

// summary shows on the collected manual's first page.
#let title-block(kicker, first, second, summary: none, outlined: true) = {
  text(8pt, fill: mute, tracking: 0.14em, upper(kicker))
  v(3pt)
  heading(level: 1, outlined: outlined, bookmarked: outlined,
    [#first#text(fill: accent, second)])
  if outlined [#metadata((kicker: kicker, title: [#first#text(fill: accent, second)],
    summary: summary)) <part>]
}

#let sec(title) = heading(level: 2, title)
#let sub(title) = heading(level: 3, title)

// "Seite #page-of(<connect>)"
#let page-of(lbl) = context counter(page).at(locate(lbl)).first()

#let panel(body, fill: card) = block(width: 100%, fill: fill,
  stroke: 0.6pt + line-c, radius: 7pt, inset: 11pt, body)

#let note(body, kind: "warn") = block(width: 100%, radius: 5pt,
  inset: (x: 9pt, y: 7pt),
  fill: if kind == "bad" { badbg } else { warnbg },
  text(fill: if kind == "bad" { bad } else { warn }, body))

// Outset keeps chips on the baseline.
#let hw(t) = box(stroke: 0.6pt + ink, radius: 2pt, inset: (x: 3pt), outset: (y: 2pt),
  text(6.8pt, weight: "bold", tracking: 0.08em, upper(t)))
#let badge(t) = box(fill: chip, radius: 2pt, inset: (x: 3.5pt), outset: (y: 2.5pt),
  text(6.5pt, fill: mute, tracking: 0.08em, upper(t)))
#let fkey(t) = box(stroke: 0.6pt + line-c, fill: card, radius: 2.5pt, inset: (x: 3pt),
  outset: (y: 2pt), text(7.5pt, weight: "semibold", t))

#let num(n) = box(baseline: 3pt, circle(radius: 7pt, fill: accent,
  align(center + horizon, text(8pt, weight: "bold", fill: white, str(n)))))

#let step(n, body, qr: none) = grid(columns: (auto, 1fr, auto), column-gutter: 7pt,
  num(n), body, if qr != none { image(qr, width: 1.7cm) })

#let btn(t) = box(fill: accent, radius: 3pt, inset: (x: 4.5pt), outset: (y: 2.5pt),
  text(8pt, weight: "semibold", fill: white, t))
#let btn2(t) = box(stroke: 0.6pt + line-c, fill: card, radius: 3pt,
  inset: (x: 4.5pt), outset: (y: 2.5pt), text(8pt, t))
#let key(t) = box(width: 11pt, outset: (y: 2.5pt), stroke: 0.6pt + line-c,
  fill: card, radius: 3pt, align(center, text(8.5pt, t)))

// dot = short, pill = long
#let s = box(baseline: -0.5pt, circle(radius: 2.6pt, fill: ink))
#let l = box(baseline: -0.5pt, rect(width: 13pt, height: 5.2pt, radius: 2.6pt, fill: ink))
#let beep(..p) = p.pos().join(h(2.5pt))

#let row(k, v) = ([*#k*], v)
#let ruled(..args) = table(inset: (x: 0pt, y: 3.5pt), column-gutter: 12pt,
  stroke: (_, y) => if y > 0 { (top: 0.5pt + line-c) }, ..args)

// The PDFs carry a 2 px margin around the 358 px card.
// No card shadow: PDF viewers draw it as a grey box.
#let card-shot(file, w) = layout(size => {
  let cw = if type(w) == ratio { w * size.width } else { w }
  let p = cw * 2 / 358
  pad(-p, image(file, width: cw + 2 * p))
})

#let console-shot(file, caption, width: 100%) = figure(
  image(file, width: width),
  caption: text(8pt, fill: mute, caption), supplement: none, numbering: none, gap: 5pt)

#let photo(file, width: 100%, height: auto) = block(width: width, height: height,
  radius: 5pt, clip: true,
  image(file, width: 100%, height: if height == auto { auto } else { 100% }, fit: "cover"))

// test/consistency reads the names.
#let cmdrow(name, args, what) = (raw(name), if args == "" { [] } else { raw(args) }, what)
