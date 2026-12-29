// Build: make manual

#import "style.typ": *
#show: manual.with(title: product + " Handbuch")

#title-block([T4rryOS Beli], [Hand], [buch], outlined: false)
#v(4pt)

#context panel(ruled(columns: (1fr, auto), align: (left, right + horizon),
  inset: (x: 0pt, y: 8pt),
  ..query(<part>).map(m => (
    link(m.location())[
      #text(7.5pt, fill: mute, tracking: 0.1em, upper(m.value.kicker)) \
      #text(14pt, weight: "bold", m.value.title) \
      #m.value.summary
    ],
    link(m.location(), text(14pt, weight: "bold", fill: accent,
      str(m.location().page()))),
  )).flatten()
))

#pagebreak()
#include "Bedienanleitung/Bedienanleitung.typ"
#pagebreak()
#include "Serviceanleitung/Serviceanleitung.typ"
