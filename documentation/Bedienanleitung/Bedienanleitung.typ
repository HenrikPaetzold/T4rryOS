// Screenshots: make page-dev. Build: make manual

#import "../style.typ": *
#show: manual.with(title: product + " Bedienanleitung")

#title-block(product, [Bedien], [anleitung],
  summary: [Am Handy: Ladezustand, Laden, Fahrt planen, was die Pieps bedeuten.
    Das Wichtigste für unterwegs.])
#product passt auf die Aufbaubatterie auf. Es entscheidet, wann der
Motor sie lädt: nur bei passender Temperatur und nur so voll, wie die nächste
Fahrt braucht, denn ein Lithium-Akku, der nicht dauernd voll steht, hält länger.

#sec[Handy verbinden] <connect>
#panel(grid(columns: (1fr, 1fr, 1fr), gutter: 14pt,
  step(1)[Zündung an oder Taste #hw[Portal Wake] am Gerät kurz drücken: das Portal ist an.],
  step(2, qr: qr-code("qr-wifi"))[Mit dem WLAN #strong(wifi.ssid) verbinden. \ Passwort: #raw(wifi.password)],
  step(3, qr: qr-code("qr-portal"))[Im Browser #strong(wifi.url) öffnen, sonst *192.168.42.1*.],
))

#sec[Die Anzeige]
#grid(columns: (7.8cm, 1fr), gutter: 16pt, align: top,
  card-shot(path("assets/status.pdf"), 100%),
  [
    - *Große Zahl:* Ladezustand in Prozent.
    - *reicht noch \~2 Tage:* bis zur Reserve, gerechnet mit dem stärksten
      Verbrauchstag der letzten Woche.
    - *Balken orange:* Reserve, bitte laden. *Rot:* Verbraucher gehen bald aus.
      Beides piept stündlich, bis geladen wird.
    - *Spannung, Strom, Temperatur* des Akkus. Über dem Strom steht, ob der
      Akku gerade geladen oder entladen wird.
    - *Farbige Zeile:* ob das Gerät das Laden erlaubt und ob Strom kommt.
    #v(4pt)
    #grid(columns: (auto, 1fr), column-gutter: 10pt, row-gutter: 9pt, align: (left + horizon, left),
      badge[synchron], [Alles genau. Der Zähler hat seit der letzten Vollladung lückenlos mitgezählt.],
      [#badge[geschätzt] #h(2pt) #text(fill: mute)[\~62]],
      [Das Gerät war zwischendurch aus und konnte nicht mitzählen. Die Zahl ist
       ungefähr. Deshalb lädt das Gerät beim nächsten Laden bis 100 %, danach stimmt
       sie wieder.],
      [#badge[unbekannt] #h(2pt) #text(fill: mute)[--]],
      [Nach dem Einbau kennt das Gerät den Ladestand noch nicht. Einmal bis 100 %
       laden, dann zeigt es ihn an.],
    )
  ],
)
#v(4pt)

#panel[
  #text(weight: "bold")[Wie weiß das Gerät, wie voll der Akku ist?]
  #v(1pt)
  Spannung allein verrät das bei Lithium-Akkus kaum. Deshalb sitzt im
  Minuskabel ein Messwiderstand (Shunt). Er misst jeden Strom, der in den Akku
  hinein- oder herausfließt, und das Gerät zählt mit wie ein Stromzähler.
  Kleine Messfehler sammeln sich dabei mit der Zeit an. Bei jeder Vollladung
  stellt sich der Zähler deshalb wieder genau auf 100 %. Damit er stimmt, bleibt
  das Gerät immer an (Schalter #hw[Ein/Aus]).

  #text(8.5pt, fill: mute)[Auf einer Fahrt lädt das Gerät von sich aus bis 100 %, wenn
  der Akku 14 Tage nicht voll war, in den letzten 3 Tagen der Fahrt erst nach 17.]

  *Der Wagen steht länger als 4 Wochen?* Ohne geplante Fahrt zeigt die Seite den
  *Einlagerungsmodus*. Passt der Ladestand, dort #btn2[OK] tippen, dann Hauptschalter und
  #hw[Ein/Aus] auf aus. Vor der nächsten Fahrt unbedingt wieder einschalten (es
  meldet sich mit #beep(s, l, s)), *sonst lädt der Motor den Akku nicht.* Danach lädt der Akku
  einmal voll.
]

#sec[Laden während der Fahrt]
// Wording as portal/js/texts.js.
#panel(ruled(columns: (6.6cm, 1fr),
  ..row[Laden freigegeben · lädt][Es kommt Strom. Sonst: _kein Ladestrom_ (z. B. Motor aus).],
  ..row[Ladeziel erreicht, Laden pausiert][Voll genug für die geplante Fahrt. Das
    schont den Akku.],
  ..row[Batterie wird geschont, Laden pausiert][Keine Fahrt geplant, voll genug zum Abstellen.],
  ..row[Laden pausiert: Zündung aus][Der Motor lädt nur mit Zündung.],
  ..row[Landstrom lädt][Bis 100 %, das Gerät kann ihn nicht abschalten.],
  ..row[Laden pausiert: zu kalt][Unter 5 °C schadet Laden dem Akku. Geht ab 8 °C weiter.],
  ..row[Laden pausiert: zu warm][Über 45 °C. Geht unter 42 °C von selbst weiter.],
  ..row[Laden pausiert: Temperaturfühler gestört][Ohne Temperatur wird nicht geladen. Fühler prüfen lassen.],
  ..row[Temperatur passt, Laden startet in … s \ Ladepause, noch … s][Damit der
    Lader nicht ständig schaltet. Ganz normal.],
))

#sec[Von Hand laden]
#grid(columns: (1fr, 1fr), gutter: 14pt, align: horizon,
  [
    #btn2[Jetzt voll laden] lädt einmal bis 100 % statt nur bis zum Ladeziel.
  ],
  note(kind: "bad")[*Landstrom ist deine Entscheidung.* Das
    Landstrom-Ladegerät lädt immer, auch bei Kälte. Bei Frost keinen Landstrom anstecken.],
)

#sec[Fahrt planen]
#grid(columns: (1fr, 1fr), gutter: 14pt,
  [
    #card-shot(path("assets/trip_plan.pdf"), 90%)
    Vor der Abfahrt mit #key[−] und #key[+] einstellen, wie viele Tage du ohne
    Landstrom unterwegs bist, dann #btn[Fahrt starten]. Das Gerät lädt den Akku
    so weit, dass er für diese Tage plus Reserve reicht.
  ],
  [
    #card-shot(path("assets/trip_run.pdf"), 90%)
    Während der Fahrt läuft die Restzeit mit. Wird es länger oder kürzer: mit
    #key[−] #key[+] das Ende verschieben und übernehmen. Ist die Fahrt vorbei,
    lädt der Akku nur noch so weit, wie es zum Abstellen gut ist.
  ],
)
// Wording as portal/js/texts.js.
#panel[
  Diese Hinweise melden sich mit #beep(l, s), höchstens dreimal im
  Abstand von 30 Minuten. Eine Antwort auf der Seite oder ein Druck auf #hw[Portal Wake] beendet das Piepsen.
  #v(3pt)
  #grid(columns: (1fr, 1fr), column-gutter: 14pt, row-gutter: 7pt,
    [*Morgen endet die Fahrt* \ #btn2("+ 1 Tag") oder mit #btn2[OK] bestätigen.
     Bei einer Fahrt von nur einem Tag entfällt das.],
    [*Die Fahrt ist vorbei* \ #btn2[Einlagern], wenn der Wagen jetzt steht, oder eine
     #btn2[Neue Fahrt] planen.],
    [*Landstrom abstecken* \ Ohne geplante Fahrt: voll genug zum Einlagern.],
    [*Willkommen zurück* \ Nach dem Einschalten: Fahrt einstellen, auch für einen Tag.],
  )
]

#sec[Akku ganz leer? Zündung, Landstrom oder Bypass-Schalter]
#panel[
  Ist die Aufbaubatterie ganz leer, bekommt das Gerät seinen Strom von der
  Zündung: Motor starten, das Gerät meldet sich mit #beep(s, l, s) und lädt den
  Akku wie gewohnt. *Landstrom lädt immer, das Ladegerät lädt am
  Gerät vorbei.* Meldet sich das Gerät auch mit laufendem Motor nicht, hilft der
  Bypass-Schalter: Er lässt den Ladestrom vom Motor direkt in den Akku.
  #v(3pt)
  #grid(columns: (1fr, 1fr), gutter: 14pt,
    step(1)[Schalter #hw[Bypass] *an* und den Motor laufen lassen. Der Akku lädt.],
    step(2)[Schalter #hw[Bypass] *aus*, sobald das Gerät wieder läuft.],
  )
  #v(3pt)
  #text(fill: bad)[*Achtung:* Den Bypass-Schalter nur benutzen, wenn das Gerät
  nicht läuft und der Akku sonst nicht geladen würde. Mit Bypass wie
  mit Landstrom schützt nichts den Akku vor Kälte, bei Frost also nicht so laden.]
]

#sec[Hinweise auf der Seite immer beachten]
#grid(columns: (1fr, 1fr), gutter: 7pt,
  note[Bypass an: Ladeschutz überbrückt.],
  note(kind: "bad")[Ladestrom bei 2,4 °C! Landstrom abstecken.],
  note[Akku fast leer. Verbraucher gehen bald aus.],
  note[Ladezustand unsicher. Nächste Ladung bis 100 %.],
  grid.cell(colspan: 2, note(kind: "bad")[Schwerwiegender interner Fehler. Fehlerspeicher beachten.]),
)

#sec[Einstellungen, PIN und Fehlerspeicher]
Beim ersten Öffnen von #text(weight: "semibold")[Einstellungen] legst du eine
PIN mit 4 bis 8 Ziffern fest. Die Werte ab Werk passen. Nur ändern, wenn
du weißt, warum. Vor dem Speichern zeigt ein Dialog jede Änderung. Dort lässt sich auch das WLAN-Passwort ändern; der WLAN-QR-Code auf
Seite #page-of(<connect>) gilt dann nicht mehr. Unter #text(weight: "semibold")[Fehlerspeicher] stehen
vergangene Probleme mit Datum. #text(weight: "semibold")[Service] ist nur für die Inbetriebnahme und fragt jedes Mal die PIN ab. Dort löscht #text(weight: "semibold")[Werkseinstellungen] alles, auch PIN und WLAN-Passwort; bei kritischen Einträgen im Fehlerspeicher erst nach 3× #hw[Portal Wake], wie beim Löschen. In der Nachtruhe piept das Gerät nur bei Bedienung am Gerät oder wenn bei Frost oder Hitze Ladestrom fließt.

*PIN oder WLAN-Passwort vergessen?* Zündung aus, #hw[Bypass] an, dann die Taste
#hw[Portal Wake] 10 Sekunden halten, bis es dreimal kurz piept: PIN gelöscht,
WLAN-Passwort wieder das von Seite #page-of(<connect>). Danach den Bypass-Schalter wieder aus.

#sec[Was die Pieps bedeuten]
#panel[
  #grid(columns: (auto, 1fr, auto, 1fr), column-gutter: 10pt, row-gutter: 5pt,
    align: (right + horizon, left + horizon),
    beep(s, l, s), [Gerät ist an (nach dem Einschalten)],
    beep(s),       [Portal an (Taste)],
    beep(l, l),    [Portal aus (Taste)],
    beep(s, s),    [Tastendruck angenommen],
    beep(l),       [Tastendruck abgelehnt],
    beep(s, s, s), [PIN zurückgesetzt],
    beep(l, s, l), [Portal startet nicht],
    beep(s, s, l), [Bypass an (Temperatur ok), alle 15 min],
    beep(l, s),    [*Ins Portal schauen*, stündlich, bei Hinweisen dreimal. #hw[Portal Wake] öffnet es],
    beep(l, l, l), [*Laden bei schädlicher Temperatur: sofort handeln!*],
    beep(l, s, s, l), [*Schwerwiegender interner Fehler*],
  )
]
