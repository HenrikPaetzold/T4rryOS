// {name} is filled by t().

var T = {
  live: {
    connecting: "verbinde …",
    live: "live",
    paused: "pausiert",
    exporting: "Export",
    off: "keine Verbindung",
    offlineToast: "<b>Keine Verbindung.</b> Mit dem WLAN <b>{{ssid}}</b> verbinden.",
    reconnected: "Wieder verbunden"
  },

  info: {
    title: "Stand",
    connection: "Verbindung",
    connPaused: "pausiert",
    connNone: "keine",
    connBuilding: "wird aufgebaut",
    connGone: "weg seit {span}",
    connLive: "live",
    lastData: "Letzte Daten",
    ignition: "Zündung",
    on: "an",
    off: "aus",
    uptime: "Gerät läuft seit",
    clock: "Gerätezeit",
    clockUnset: "nicht gestellt",
    clockOk: "stimmt",
    clockDrift: "weicht {span} ab",
    soc: "Ladezustand",
    socNoShunt: "ohne Shunt",
    socUnsure: "unsicher",
    socEstimated: "geschätzt",
    socUnknown: "unbekannt",
    socSynced: "synchron",
    lastFull: "Zuletzt voll",
    lastFullUnknown: "Zeitpunkt unbekannt",
    lastFullNever: "noch nicht erkannt",
    today: "heute",
    yesterday: "gestern",
    daysAgo: "vor {n} Tagen",
    clockFromPhone: "Uhr vom Handy gestellt",
    settings: "Einstellungen",
    unsaved: "nicht gespeichert",
    onDevice: "auf dem Gerät",
    trip: "Fahrt",
    tripUnsaved: "Änderung nicht übernommen",
    tripRunning: "läuft",
    tripNone: "keine geplant"
  },

  battery: {
    voltage: "Spannung",
    current: "Strom",
    charging: "Laden",
    discharging: "Entladen",
    resting: "Ruhe",
    temperature: "Temperatur",
    noSensor: "Sensor --",
    synced: "synchron",
    estimated: "geschätzt",
    unknown: "unbekannt",
    noShunt: "kein Shunt",
    noSoc: "Ladezustand nicht verfügbar",
    unknownSoc: "Ladezustand unbekannt",
    lastsUnder1: "reicht noch < 1 Tag",
    lasts: "reicht noch ~{days}",
    inReserve: "Reserve, bitte laden",
    reserveCharging: "Reserve, lädt",
    nearCutoff: "Schaltet bald ab, bitte laden",
    nearCutoffCharging: "Fast leer, lädt",
    source: { measured: "stärkster Tag", manual: "Startwert", fallback: "Schätzwert" },
    perDay: "Ah/Tag"
  },

  pill: {
    connecting: "Verbinde …",
    offline: "Keine Verbindung",
    none: "Laden freigegeben",
    cold: "Laden pausiert: zu kalt",
    hot: "Laden pausiert: zu warm",
    sensor: "Laden pausiert: Temperaturfühler gestört",
    delay: "Temperatur passt, Laden startet in {s} s",
    minoff: "Ladepause, noch {s} s",
    storage: "Ladeziel erreicht, Laden pausiert",
    parked: "Batterie wird geschont, Laden pausiert",
    ignition: "Laden pausiert: Zündung aus",
    shore: "Landstrom lädt",
    flowing: " · lädt",
    notFlowing: " · kein Ladestrom"
  },

  // Quoted in the Bedienanleitung.
  notice: {
    critical: "Ladestrom bei {temp}! {action}",
    criticalShore: "Landstrom abstecken.",
    criticalBypass: "Bypass ausschalten.",
    firmware: "Schwerwiegender interner Fehler. Fehlerspeicher beachten.",
    acknowledge: "Alarm beenden",
    bypass: "Bypass an: Ladeschutz überbrückt.",
    lowBattery: "Akku fast leer. Verbraucher gehen bald aus.",
    implausible: "Ladezustand unsicher. Nächste Ladung bis 100 %.",
    estimated: "Ladezustand geschätzt. Nächste Ladung bis 100 %.",
    unknown: "Ladezustand unbekannt. Einmal bis 100 % laden."
  },

  // By name, see js/notices.js. Quoted in the Bedienanleitung.
  notices: {
    ok: "OK",
    poweredOn: {
      title: "Willkommen zurück",
      off: "{days} abgeschaltet.",
      full: "Beim Fahren lädt die Batterie jetzt einmal voll, damit die Anzeige wieder stimmt.",
      text: "Wie lange fährst du? Auch einen Tag bitte einstellen.",
      plan: "Fahrt planen",
      park: "Weiter einlagern"
    },
    unplugShore: {
      title: "Landstrom abstecken",
      text: "Die Batterie ist voll genug zum Einlagern. Landstrom lädt sie sonst bis 100 %."
    },
    tripSoon: {
      title: "Morgen endet die Fahrt",
      today: "Heute endet die Fahrt",
      text: "Danach lädt die Batterie nur noch bis zum Ladeziel fürs Abstellen.",
      extend: "+ 1 Tag"
    },
    tripOver: { title: "Die Fahrt ist vorbei" },
    tripEnded: { title: "Die Fahrt ist beendet" },
    afterTrip: "Den Wagen jetzt abstellen oder gleich weiterfahren?",
    park: "Einlagern",
    next: "Neue Fahrt"
  },

  // The card without a trip, by the state of charge. Markup allowed. Quoted in the Bedienanleitung.
  parking: {
    title: "Einlagerungsmodus",
    next: "Neue Fahrt",
    spared: "Keine Fahrt geplant. Der Motor lädt die Batterie nur bis <b>{pct} %</b>, das schont sie.",
    full: "Keine Fahrt geplant. Solange das Gerät an ist, lädt der Motor die Batterie bis <b>100 %</b>.",
    source: { engine: "Der Motor", shore: "Landstrom", unknown: "Das Ladegerät" },
    charging: "{source} lädt mit {a} A",
    left: ", noch etwa {time}",
    keepOn: "Gerät so lange anlassen.",
    unplugOff: "Vor dem Ausschalten abstecken.",
    unplugRun: "Abstecken und Verbraucher weiterlaufen lassen.",
    saved: "Ladestand gespeichert. Du kannst jetzt ausschalten.",
    ready: ["Steht der Wagen länger als 4 Wochen? Dann für die Langzeiteinlagerung jetzt den Hauptschalter ausschalten und <b>T4rry Life Support</b> (<b>Ein/Aus</b>) abschalten.",
            "Danach lädt der Motor die Batterie nicht mehr, bis <b>T4rry Life Support</b> wieder an ist."],
    high: "Der Ladestand der Batterie ist zu hoch für eine Langzeiteinlagerung.",
    run: "Gerät anlassen und Verbraucher weiterlaufen lassen, zum Beispiel die Kühlbox: noch etwa {time}, höchstens {max}. Danach den Ladestand erneut prüfen.",
    runSame: "Gerät anlassen und Verbraucher weiterlaufen lassen, zum Beispiel die Kühlbox: noch höchstens {time}. Danach den Ladestand erneut prüfen.",
    runOpen: "Gerät anlassen und Verbraucher weiterlaufen lassen, zum Beispiel die Kühlbox. Morgen den Ladestand erneut prüfen.",
    low: ["Der Ladestand der Batterie ist zu niedrig für eine Langzeiteinlagerung.",
          "Gerät anlassen und erst mit Motor oder Landstrom laden."],
    unknown: ["Der Ladestand der Batterie ist gerade nicht bekannt. Vor einer Langzeiteinlagerung erneut prüfen."]
  },

  readings: { title: "Anschlüsse" },

  trip: {
    next: "Neue Fahrt planen",
    running: "Laufende Fahrt",
    left: "noch {time}",
    planned: "{days} geplant",
    ends: "Endet am {date}",
    newEnd: "Neues Ende: {date}",
    noClock: "Uhr nicht gestellt, die Restzeit läuft nicht mit.",
    moveEnd: "Ende verschieben",
    preview: "Ladeziel: {pct} %, reicht für {days} plus Reserve",
    start: "Fahrt starten",
    apply: "Übernehmen",
    applyChange: "Änderung übernehmen",
    stop: "Fahrt beenden",
    active: "Gerade eingestellt: Ladeziel {pct} %",
    confirmLong: "Das ist sehr lang. Wirklich eine Fahrt über {days} planen?",
    confirmStop: "Fahrt jetzt beenden?",
    confirmStopTarget: "Danach lädt der Akku nur noch bis zum Ladeziel fürs Abstellen.",
    started: "Fahrt gestartet. Gute Reise!",
    changed: "Fahrt geändert",
    stopped: "Fahrt beendet",
    notApplied: "Fahrt nicht übernommen: {err}",
    notStopped: "Fahrt nicht beendet: {err}"
  },

  full: {
    title: "Einmal voll laden",
    button: "Jetzt voll laden",
    hint: "Lädt einmal bis 100 % statt nur bis zum Ladeziel."
  },

  settings: {
    title: "Einstellungen",
    pin: "PIN",
    pinNew: "Neue PIN (4 bis 8 Ziffern)",
    pinRepeat: "PIN wiederholen",
    unlock: "Entsperren",
    pinSet: "PIN festlegen",
    battery: "Akku",
    capacity: "Kapazität <span id=\"cap\">–</span> Ah",
    reservePct: "Reserve (%)",
    storagePct: "Ladeziel beim Abstellen (%)",
    manualDailyAh: "Startwert Tagesverbrauch (Ah)",
    dailyAuto: "automatisch",
    dailyHint: "Gilt bis zum ersten gemessenen Nutzungstag.",
    dailyReplaced: "Durch Messung ersetzt.",
    bpCutoffV: "Abschaltspannung BatteryProtect (V)",
    quiet: "Nachtruhe",
    quietFrom: "von (Uhr)",
    quietTo: "bis (Uhr)",
    quietHint: "In der Nachtruhe piept das Gerät nur bei Bedienung am Gerät oder wenn bei Frost oder Hitze Ladestrom fließt.",
    save: "Speichern",
    discard: "Änderungen verwerfen",
    cancel: "Abbrechen",
    delete: "Löschen",
    forget: "Gelerntes vergessen",
    forgetHint: "Tagesverbrauch, Zellverlust und Ladewirkungsgrad. <b>Zellverlust braucht Monate zum Neulernen.</b>",
    wipe: "Werkseinstellungen",
    wipeHint: "<b>Löscht alles:</b> Einstellungen, PIN, WLAN-Passwort, Gelerntes, Ladestand, Fehlerspeicher. Danach Neustart.",
    confirmSave: "Änderungen übernehmen?",
    change: "{label}: {from} → {to}",
    on: "an",
    off: "aus",
    clock: "Uhr",
    clockNow: "Gerätezeit <span id=\"clk\">–</span>",
    clockUnset: "nicht gestellt",
    setClock: "Uhr auf Handyzeit stellen",
    service: "Service",
    serviceHint: "Nur bei der Inbetriebnahme. Falsche Werte verfälschen Ladeziel und Prognose.",
    syncHint: "Passiert bei jeder Vollladung von selbst. <b>Nur bei vollem Akku.</b>",
    sync: "Ladezustand auf 100 % setzen",
    confirmSync: "Anzeige fest auf 100 % setzen? Nur wenn der Akku wirklich voll ist.",
    clearLog: "Fehlerspeicher löschen",
    confirmClearLog: "Alle Einträge im Fehlerspeicher löschen?",
    pinChange: "PIN ändern",
    wifi: "WLAN-Passwort",
    wifiNew: "Neues Passwort (8 bis 63 Zeichen, ohne Leerzeichen)",
    wifiChange: "Passwort ändern",
    wifiDefault: "Passwort ab Werk",
    confirmWifiDefault: "WLAN-Passwort auf das ab Werk zurücksetzen?",
    wifiHint: "Gilt ab dem nächsten Einschalten des Portals."
  },

  log: {
    title: "Fehlerspeicher",
    all: "Alle",
    battery: "Akku",
    hardware: "Hardware",
    firmware: "Firmware",
    csv: "Fehlerspeicher als CSV",
    diagCsv: "Technische Diagnose als CSV",
    exporting: "Export läuft …",
    exported: "Exportiert: {n} Einträge",
    exportedOne: "Exportiert: 1 Eintrag",
    exportFailed: "Export fehlgeschlagen",
    loading: "Lädt …",
    empty: "Keine Einträge",
    // EventLog::categoryName
    cat: {
      "SENSOR ERROR": "Temperaturfühler defekt",
      "HIGH TEMP": "Zu warm zum Laden",
      "COLD BLOCK": "Zu kalt zum Laden",
      "BATTERY LOW": "Akku fast leer",
      "SOC UNSYNC": "Lange nicht voll geladen",
      "SOC UNSYNCED": "Lange nicht voll geladen",
      "CHARGE WHILE BLOCKED": "Geladen, obwohl gesperrt",
      "SOC IMPLAUSIBLE": "Ladezustand unsicher",
      "WATCHDOG CHARGE": "Neustart: Ladesteuerung hing",
      "WATCHDOG BATTERY": "Neustart: Akkumessung hing",
      "WATCHDOG PORTAL": "Neustart: WLAN-Portal hing",
      "WATCHDOG SERIALCMD": "Neustart: USB-Konsole hing",
      "WATCHDOG FLASHLOG": "Neustart: Speicher hing",
      "WATCHDOG": "Neustart: Gerät hing",
      "CRASH": "Neustart nach Absturz",
      "STACK OVERFLOW": "Neustart: Stack übergelaufen",
      "OUT OF MEMORY": "Neustart: Arbeitsspeicher voll",
      "BROWNOUT": "Neustart: Spannung eingebrochen",
      "FIRMWARE ALARM ACK": "Interner Fehler quittiert",
      "WATCHDOG PORTS": "Neustart: Anschlüsse hingen"
    }
  },

  banner: {
    saved: "Einstellungen gespeichert",
    notSaved: "Nicht gespeichert: {err}",
    clockSynced: "Uhrzeit synchronisiert",
    clockFailed: "Uhr stellen fehlgeschlagen: {err}",
    pinTooShort: "Die PIN ist zu kurz: mindestens 4 Ziffern",
    pinTooLong: "Die PIN ist zu lang: höchstens 8 Ziffern",
    pinMismatch: "Die beiden PINs sind nicht gleich",
    pinSet: "PIN festgelegt",
    pinNotSet: "PIN nicht festgelegt: {err}",
    pinChanged: "PIN geändert",
    pinNotChanged: "PIN nicht geändert: {err}",
    notChanged: "Nicht geändert: {err}",
    wifiChanged: "WLAN-Passwort geändert",
    wifiDefault: "WLAN-Passwort wieder ab Werk",
    failed: "Fehlgeschlagen: {err}",
    waiting: { clearlog: "Lösche Fehlerspeicher …", wipe: "Setze zurück …" },
    logClearFailed: "Löschen fehlgeschlagen",
    action: {
      full: "Vollladen angefordert",
      sync: "Ladezustand auf 100 % gesetzt",
      clearlog: "Löschen erfolgreich",
      forget: "Gelerntes vergessen",
      wipe: "Zurückgesetzt. Gerät startet neu, WLAN-Passwort ab Werk.",
      ackfw: "Alarm beendet"
    }
  },

  err: {
    "busy": "Gerät gerade beschäftigt, bitte nochmal versuchen",
    "not resting": "Es fließt noch Strom, bitte warten bis der Akku ruht",
    "not full": "Laut Spannung ist der Akku noch nicht voll",
    "no shunt fitted": "Kein Shunt verbaut",
    "no reading": "Gerade keine Messwerte",
    "settings not loaded": "Einstellungen werden noch geladen, bitte kurz warten",
    "bad request": "Ungültige Eingabe",
    "out of range": "Wert außerhalb des Bereichs",
    "missing unix": "Uhrzeit fehlt",
    "unknown action": "Unbekannte Aktion",
    "not found": "Nicht gefunden",
    "keine Verbindung": "Keine Verbindung zum Gerät",
    "pin not set": "Bitte zuerst eine PIN festlegen",
    "wrong pin": "Falsche PIN",
    "pin locked": "Zu viele Fehlversuche, bitte eine Minute warten",
    "bad pin": "Die PIN muss 4 bis 8 Ziffern haben",
    "bad wifi password": "Das Passwort braucht 8 bis 63 Zeichen ohne Leerzeichen",
    unknown: "Fehler ({code})"
  },

  unit: {
    day: "{n} Tag",
    days: "{n} Tage",
    hour: "{n} Stunde",
    hours: "{n} Stunden",
    daysHours: "{days} {h} Std",
    hoursMinutes: "{h} Std {m} Min",
    minutes: "{m} Min",
    seconds: "{s} s"
  }
};

function t(text, vars) {
  return text.replace(/\{(\w+)\}/g, function (m, k) { return vars && k in vars ? vars[k] : m; });
}

function tk(path) {
  return path.split(".").reduce(function (o, k) { return o && o[k]; }, T);
}

// data-t: text, data-th: markup.
[].forEach.call(document.querySelectorAll("[data-t]"), function (el) {
  el.textContent = tk(el.getAttribute("data-t"));
});
[].forEach.call(document.querySelectorAll("[data-th]"), function (el) {
  el.innerHTML = tk(el.getAttribute("data-th"));
});
