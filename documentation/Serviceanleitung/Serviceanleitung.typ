// Screenshots: make console-shots. Build: make manual

#import "../style.typ": *
#show: manual.with(title: product + " Serviceanleitung",
  footer: product + " · Service")

#title-block(product, [Service], [anleitung],
  summary: [Diagnose-Konsole über USB, wenn etwas nicht stimmt: Messwerte,
    Fehlerspeicher, Einstellungen, Firmware.])
Das USB-Kabel ist der Zugang, die Konsole fragt keine PIN. Bedienung auf Englisch.

#sec[Starten]

Voraussetzung: macOS, Linux oder Windows mit Python ab 3.9 (oder `uv`), ein
USB-Datenkabel. Der erste Start braucht einmal Internet, danach nicht mehr.

#table(columns: (auto, 1fr), column-gutter: 12pt,
  table.hline(stroke: 0.5pt + line-c),
  [*macOS, Linux*], [`./diagnostics/t4rry-diag` oder `make diag`],
  [*macOS, Finder*], [Doppelklick auf `diagnostics/T4rry Diagnostics.command`],
  [*Windows*], [`diagnostics\t4rry-diag.cmd`],
  table.hline(stroke: 0.5pt + line-c),
  [`--doctor`], [Zeigt, was fehlt, mit dem Befehl zum Nachinstallieren.],
  [`--demo [Zustand]`], [Simuliertes Gerät, z. B. `--demo critical`. #fkey[Strg+S] wechselt den Zustand.],
  [`--virtual [Zustand]`], [Simuliertes Gerät hinter einem echten seriellen Port (macOS, Linux), mit Update.],
  [`--port <Port>`], [Bestimmter Port, z. B. `/dev/cu.usbmodem1101` oder `COM5`.],
  [`--exec "<Befehl>"`], [Ein Befehl, Antwort als JSON, dann Ende.],
  table.hline(stroke: 0.5pt + line-c),
)

Der Startbildschirm wartet auf das Gerät. Sind die ersten Messwerte da, geht es
mit Enter weiter; antwortet keins, beendet #fkey[Strg+Q].

#note[*Linux:* einmal `sudo usermod -aG dialout $USER`, ab- und wieder anmelden.]

#note(kind: "bad")[*Im Fahrzeug nur mit dem Laptop im Akkubetrieb.* Lädt er am
12-V-Netz, läuft seine Masse am Messwiderstand vorbei und der Strom stimmt nicht.]

#sec[Bedienung]

#table(columns: (auto, 1fr), column-gutter: 12pt,
  table.hline(stroke: 0.5pt + line-c),
  fkey[F1], [*Overview:* Akku, Laden, Bewertung, Fahrt, Verlauf, Pieps live],
  fkey[F2], [*Features:* Pieps-Gruppen schalten, stummschalten, Zeiten],
  fkey[F3], [*Control:* Fahrt, Einstellungen, PIN, WLAN-Passwort, Uhr, Laden, Portal, Summer, Neustart],
  fkey[F4], [*Faults:* Fehlerspeicher, Export, Löschen],
  fkey[F5], [*Firmware:* bauen, prüfen, aktualisieren],
  fkey[F6], [*Terminal:* Datenverkehr und Befehlszeile],
  fkey[Strg+R], [alles neu einlesen],
  fkey[Strg+Q], [beenden],
  table.hline(stroke: 0.5pt + line-c),
)

#console-shot(path("assets/console-overview.svg"), [Übersicht (#fkey[F1]).], width: 78%)

#table(columns: (auto, 1fr), column-gutter: 12pt,
  table.hline(stroke: 0.5pt + line-c),
  [*SYNCED / ESTIMATE*], [Zähler genau / geschätzt; bei geschätzt lädt das Gerät beim nächsten Mal bis 100 %.],
  [*RELEASED / HELD*], [Ladeausgang frei / gesperrt, mit Grund.],
  [*Verdicts*], [Rot: sofort handeln. Gelb: ansehen. Grün: alles gut. Darunter stumme und abgeschaltete Pieps.],
  [*Ereignisse*], [Jeder Piep mit Muster; „(held back)“: zurückgehalten von Stummschaltung, Schalter oder Ruhezeit.],
  [*PIN*], [Die aktuelle PIN im Klartext.],
  table.hline(stroke: 0.5pt + line-c),
)

#sec[Pieps-Gruppen (F2)]

Zeile wählen, dann *On / off* (bleibt gespeichert), *Mute...* (15 min bis 24 h
oder bis zum Neustart; ein Neustart beendet jede Stummschaltung), *Unmute*,
*Timings...*. Ruhezeit (siehe Pieps) braucht die Uhr.

#table(columns: (auto, 1fr, auto), column-gutter: 10pt,
  table.hline(stroke: 0.5pt + line-c),
  [*Gruppe*], [*Was*], [*Zeiten (Standard, Bereich)*],
  table.hline(stroke: 0.5pt + line-c),
  `chimes`, [alle Pieps außer dem kritischen Alarm; stumm geschaltet auch dieser], [–],
  `acks`, [was Taste oder Konsole auslöst (Portal, PIN, Quittung), Gerät an], [–],
  `bypass`, [Bypass zu (Temperatur ok): sofort, dann Erinnerung], [`intervalMin` 15, 1–240],
  `faults`, [Ins Portal schauen: Akku fast leer, bis geladen wird; Fehler, bis Kurzdruck; Fahrtende, 3× alle 30 min], [`intervalMin` 60, 1–720],
  `critical`, [Laden bei schädlicher Temperatur; *nur stummschaltbar*], [`intervalS` 30, 10–600 \ `lateIntervalMin` 5, 1–60 \ `urgentRepeats` 10, 1–100],
  `firmware`, [Interner Fehler; *nur stummschaltbar*], [5 min, nach 6× 10 min (fest)],
  `quiet`, [Ruhezeit, Ortszeit; aus ab Werk], [`fromHour` 21, `toHour` 6 \ `acks` 1 (Bedienung am Gerät piept)],
  `portal`, [WLAN-Portal folgt der Zündung; an ab Werk, braucht die Zündungserkennung], [`timeoutMin` 5, 1–120],
  table.hline(stroke: 0.5pt + line-c),
)

Zeitzone: `tz`, Sommerzeit automatisch.

#sec[Steuern (F3)]

#table(columns: (auto, 1fr), column-gutter: 12pt,
  table.hline(stroke: 0.5pt + line-c),
  [*Trip*], [Fahrt über n Tage starten (0 beendet), beenden, oder Ende auf `YYYY-MM-DD HH:MM` (Ortszeit) legen.],
  [*Settings*], [Reserve 5–40 %, Lagerziel 40–80 %, Startwert Tagesverbrauch 5–100 Ah (bis zum ersten Messtag), BatteryProtect 10–12,5 V.],
  [*PIN*], [Setzen (4–8 Ziffern) oder löschen. Die aktuelle steht über dem Feld.],
  [*WiFi password*], [Eigenes WLAN-Passwort (8–63 Zeichen, ohne Leerzeichen) oder *Factory default*; gilt ab dem nächsten Portal-Start.],
  [*Set clock*], [Uhr im Gerät auf die des Rechners.],
  [*Charge to 100 % once*], [Bis zur nächsten Vollladung bis 100 % laden.],
  [*Mark full and synced*], [Zähler auf 100 % und genau. Nur bei nachweislich vollem Akku.],
  [*Set SoC*], [Ladezustand von Hand, gilt als Schätzung.],
  [*Portal on / off*], [WLAN-Portal ein oder aus.],
  [*Play*, *Play all*], [Summertest, auch wenn stumm oder aus.],
  [*Restart*], [Neustart; der Zähler läuft danach weiter.],
  [*Factory reset*], [Löscht alles: Einstellungen, Fahrt, PIN, WLAN-Passwort, Features, Gelerntes, Ladestand, Fehlerspeicher, Diagnose. Danach Neustart. Mit `RESET` bestätigen.],
  table.hline(stroke: 0.5pt + line-c),
)

#sec[Fehlerspeicher (F4)]

*Export CSV* schreibt nach `diagnostics/exports/`, *Export diagnostics* die Diagnose
daneben (auch `t4rry-diag --export-diag`). *Clear log* löscht beides und meldet erst, wenn
alles leer zurückgelesen ist. Mit kritischen Einträgen löscht das Portal erst nach genau
3× #hw[Portal Wake] binnen 10 s.
Spalte *Group*: `battery`, `hardware`, `firmware`.

#table(columns: (auto, 1fr), column-gutter: 12pt,
  table.hline(stroke: 0.5pt + line-c),
  `SENSOR ERROR`, [Temperaturfühler antwortet nicht; kein Laden. *Kritisch.*],
  `HIGH TEMP`, [Zu warm zum Laden.],
  `COLD BLOCK`, [Zu kalt zum Laden.],
  `BATTERY LOW`, [Nahe der BatteryProtect-Abschaltung.],
  `SOC UNSYNCED`, [Zähler nicht synchronisiert.],
  `CHARGE WHILE BLOCKED`, [Ladestrom trotz Temperatursperre (Landstrom oder Bypass). *Kritisch.*],
  `SOC IMPLAUSIBLE`, [Zähler und Ruhespannung passen nicht zusammen.],
  `WATCHDOG CHARGE`, [Neustart: Ladesteuerung hing. *Kritisch.*],
  `WATCHDOG BATTERY`, [Neustart: Akkumessung hing. *Kritisch.*],
  `WATCHDOG PORTAL`, [Neustart: WLAN-Portal hing. *Kritisch.*],
  `WATCHDOG SERIALCMD`, [Neustart: USB-Konsole hing. *Kritisch.*],
  `WATCHDOG FLASHLOG`, [Neustart: Speichern hing. *Kritisch.*],
  `WATCHDOG`, [Neustart: Gerät hing. *Kritisch.*],
  `CRASH`, [Neustart nach Absturz. *Kritisch.*],
  `STACK OVERFLOW`, [Neustart: Stack übergelaufen. *Kritisch.*],
  `OUT OF MEMORY`, [Neustart: Arbeitsspeicher voll. *Kritisch.*],
  `BROWNOUT`, [Neustart: Spannung eingebrochen.],
  `FIRMWARE ALARM ACK`, [Interner Fehler quittiert.],
  `WATCHDOG PORTS`, [Neustart: Anschlüsse von hardware2 hingen. *Kritisch.*],
  table.hline(stroke: 0.5pt + line-c),
)

#sec[Firmware aktualisieren (F5)]

Fahrt, Einstellungen, Verlauf, Fehlerspeicher und Zähler bleiben erhalten. Die
Konsole lehnt jede Firmware ab, bei der das nicht sicher ist.

#enum(
  [Firmware wählen: zuletzt gebaut (`flash/`) oder aus `diagnostics/firmware/`. *Build* baut neu.],
  [*Check* prüft ohne Änderung.],
  [*Update...* sichert den Zähler, startet den Bootloader, kopiert, verbindet neu und vergleicht Fahrt und Zähler. Ladeausgang ca. 30 s aus, Kabel stecken lassen.],
)

#console-shot(path("assets/console-firmware.svg"), [Firmware (#fkey[F5]) nach einem Update.])

#table(columns: (auto, 1fr), column-gutter: 12pt,
  table.hline(stroke: 0.5pt + line-c),
  [*Abgelehnt mit*], [*Bedeutung*],
  table.hline(stroke: 0.5pt + line-c),
  [`Would be lost: ...`], [Die neue Firmware kann eine gespeicherte Datei nicht lesen; die Meldung nennt welche.],
  [`Image overlaps the filesystem`], [Die Datei würde gespeicherte Daten löschen. Nicht aufspielen.],
  [`No answer to 'info'`], [Ohne Antwort kein Update; Verbindung prüfen.],
  [`Not an RP2350 image`], [Falsche Firmware.],
  [`Restart refused by the device`], [Der Zähler konnte nicht gesichert werden. Nochmal versuchen.],
  table.hline(stroke: 0.5pt + line-c),
)

Verlust bewusst in Kauf nehmen: Konsole mit `--allow-data-loss` starten.

*Last reset*: Grund des letzten Starts.

#note(kind: "bad")[*Notweg ohne Konsole:* #hw[Bootsel] auf dem Pico halten, USB
anstecken, die `.uf2` auf das Laufwerk `RP2350` ziehen. Danach zeigt das Gerät
eine Schätzung und lädt beim nächsten Mal bis 100 %.]

#sec[Befehle (F6)]

Befehle in der Zeile unten eintippen; das Gerät antwortet in Klartext. Geht auch
mit jedem seriellen Terminal: `screen /dev/cu.usbmodem* 115200` (Mac),
`screen /dev/ttyACM0 115200` (Linux), PuTTY (Windows). Getipptes wird nicht
angezeigt. Das WLAN-Passwort zeigt die Konsole nie an.

#set text(size: 8.6pt)
#table(columns: (auto, auto, 1fr), column-gutter: 10pt,
  table.hline(stroke: 0.5pt + line-c),
  [*Befehl*], [*Argumente*], [*Wirkung*],
  table.hline(stroke: 0.5pt + line-c),
  ..cmdrow("help", "", [Alle Befehle mit kurzer Erklärung.]),
  ..cmdrow("info", "", [Firmware-Version, Codename, Bauzeit, Protokoll, eingebaute Hardware, Format-Stempel, Dateisystem.]),
  ..cmdrow("status", "", [Alle Messwerte, genau die Felder des Portals.]),
  ..cmdrow("log", "[clear]", [Fehlerspeicher ausgeben; `log clear` löscht ihn und die Diagnose.]),
  ..cmdrow("diag", "", [Technische Diagnose als CSV: Builds, Zusammenfassung je Code, Einzeleinträge.]),
  ..cmdrow("ack", "", [Internen Fehler quittieren.]),
  ..cmdrow("time", "[<unix>]", [Uhr lesen, oder stellen (Sekunden seit 1970, UTC).]),
  ..cmdrow("tz", "[<minutes> eu|fixed]", [Zeitzone: Winter-Offset in Minuten, `eu` = Sommerzeit. Ab Werk `60 eu`.]),
  ..cmdrow("trip", "<days> | end <unix>", [Fahrt über n Tage (0 beendet), oder ihr Ende verlegen.]),
  ..cmdrow("set", "<key> <value>", [`reservePct`, `storagePct`, `manualDailyAh`, `bpCutoffV`.]),
  ..cmdrow("pin", "[<digits> | clear]", [PIN anzeigen, setzen oder löschen.]),
  ..cmdrow("wifi", "<password> | default", [WLAN-Passwort des Portals setzen oder auf das ab Werk; ab dem nächsten Portal-Start.]),
  ..cmdrow("soc", "<percent>", [Ladezustand von Hand, als Schätzung.]),
  ..cmdrow("sync", "", [Voll und synchron markieren (Inbetriebnahme).]),
  ..cmdrow("full", "", [Bis zur nächsten Vollladung bis 100 % laden.]),
  ..cmdrow("portal", "on | off", [WLAN-Portal an oder aus.]),
  ..cmdrow("io", "", [Klemmen `IO1`–`IO4` von hardware2: Rolle, Ausgang, Messwert.]),
  ..cmdrow("readings", "", [Werte der Anschlüsse und Eingänge von hardware2.]),
  ..cmdrow("features", "", [Alle Feature-Gruppen mit Schalter, Stummschaltung und Zeiten.]),
  ..cmdrow("feature", "<group> on|off", [Gruppe dauerhaft schalten; mit `<key> <value>` statt `on|off` eine Zeit setzen.]),
  ..cmdrow("mute", "<group> <min>|boot", [Gruppe für Minuten oder bis zum Neustart stumm.]),
  ..cmdrow("unmute", "<group> | all", [Stummschaltung beenden.]),
  ..cmdrow("chime", "<name> | all", [Summertest, piept auch bei Stummschaltung.]),
  ..cmdrow("reboot", "[bootsel] [force]", [Zähler sichern, neu starten; `bootsel` startet den Bootloader, `force` überspringt die Sicherung.]),
  ..cmdrow("forget", "", [Gelerntes vergessen: Tagesverbrauch, Zellverlust, Ladewirkungsgrad.]),
  ..cmdrow("reset", "", [Werkseinstellungen, alles gelöscht (siehe Factory reset).]),
  table.hline(stroke: 0.5pt + line-c),
)
#set text(size: 9.3pt)

Groß- und Kleinschreibung ist egal; `clear` ist kurz für `log clear`. Das
Protokoll für Programme steht in `documentation/documentation.md`.

#sec[Pieps]

#table(columns: (auto, auto, 1fr, auto, auto), column-gutter: 10pt,
  table.hline(stroke: 0.5pt + line-c),
  [*Muster*], [*Name*], [*Bedeutung*], [*Gruppe*], [*Prio*],
  table.hline(stroke: 0.5pt + line-c),
  beep(s, l, s), `hello`, [Gerät eingeschaltet (nicht nach Neustart)], `acks`, [4],
  beep(s), `portalUp`, [Portal an (Taste, Konsole)], `acks`, [4],
  beep(l, l), `portalDown`, [Portal aus (Taste, Konsole)], `acks`, [4],
  beep(s, s), `accepted`, [Tastendruck angenommen], `acks`, [4],
  beep(l), `failed`, [Tastendruck abgelehnt], `acks`, [4],
  beep(s, s, s), `pinReset`, [PIN zurückgesetzt], `acks`, [4],
  beep(l, s, l), `apFailed`, [Portal startet nicht], `acks`, [4],
  beep(s, s, l), `bypassSafe`, [Bypass zu, Temperatur ok; sofort, dann alle 15 min], `bypass`, [3],
  beep(l, s), `faultStanding`, [Ins Portal schauen: Akku fast leer, Fehler oder Fahrtende; Kurzdruck quittiert alles außer Akku fast leer], `faults`, [3],
  beep(l, l, l), `bypassCritical`, [Laden bei schädlicher Temperatur: sofort handeln], `critical`, [1],
  beep(l, s, s, l), `firmwareAlarm`, [Interner Fehler, bis `ack`], `firmware`, [2],
  table.hline(stroke: 0.5pt + line-c),
)

Es piept nur das höchste Fällige. Portal-Aktionen piepen nicht, die Seite zeigt das Ergebnis. Ruhezeit: nur Prio 1 und Bedienung am Gerät.


#sec[Fehlersuche]

#table(columns: (auto, 1fr), column-gutter: 12pt,
  table.hline(stroke: 0.5pt + line-c),
  [`No Raspberry Pi Pico found on USB`], [Ladekabel statt Datenkabel, oder Pico ohne Strom.],
  [`No permission to open ...`], [Linux: Gruppe `dialout`, siehe *Starten*.],
  [`... opened, but no answer`], [Gerät startet gerade; die Konsole verbindet sich selbst wieder. Sonst USB neu stecken.],
  [`Device speaks t4/...`], [Firmware und Konsole verschieden alt: Firmware aktualisieren.],
  [`... is in use by another program`], [Arduino IDE, `screen` oder eine zweite Konsole schließen.],
  [Kein Bootlaufwerk], [Mit `picotool` geht es ohne; sonst Notweg mit #hw[Bootsel].],
  table.hline(stroke: 0.5pt + line-c),
)

#sec[Inbetriebnahme]

Vollständige Liste: `documentation/hardware.md`, Prüfplan: `documentation/test-plan.md`.

#enum(
  [Konsole starten: Firmware und Protokoll werden angezeigt.],
  [*Set clock*.],
  [*Play all*: zehn Pieps, alle unterscheidbar.],
  [Akku nachweislich voll: *Mark full and synced*; sonst einmal voll laden.],
  [PIN setzen.],
  [*Restart*: danach gleicher Ladezustand, weiter *SYNCED*.],
  [Bypass kurz an: `bypassSafe` in den Ereignissen.],
  [`critical` ausschalten wollen: muss abgelehnt werden.],
  [*Check* mit der laufenden Firmware: alles grün.],
)

#sec[Vor der Reise]

#enum(
  [Konsole auf dem Reise-Laptop einmal mit, dann ohne Internet starten; `--doctor` grün außer „Pico on USB“.],
  [Laufende `.uf2` nach `diagnostics/firmware/` legen.],
  [Geprüftes USB-Datenkabel ins Fahrzeug.],
  [Diese Anleitung aufs Handy.],
  [Einmal im Fahrzeug durchspielen: anschließen, auslesen, exportieren, *Restart*, abziehen.],
)
