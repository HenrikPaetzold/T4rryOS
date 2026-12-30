# Test plan

Levels: L0 automated, L1 console without hardware, L2 Pico alone, L3 full board, L4 environment,
L5 vehicle, L6 field readiness. Passed checks go into [`test-results.md`](test-results.md) with date
and firmware. Installation steps: [commissioning](hardware.md#commissioning).

Kinds: **auto** in `make test` and CI · **manual** by hand, no hardware · **bench** on the desk ·
**van** installed · **env** heat, cold, endurance.

## L0 Automated

| ID | What | Kind |
|---|---|---|
| T0.1 | Host unit tests, one suite per `logic/` module (`test/test_*.cpp`) | auto |
| T0.2 | Portal JS against a DOM stand-in (`test/js/`) | auto |
| T0.3 | Consistency of firmware, page, page-dev, console, demo device, Serviceanleitung and `documentation.md` | auto |
| T0.4 | Console against its demo device: protocol, refusals, events, updates | auto |
| T0.5 | Console over the virtual serial port (pty + pyserial): wire format, restart, a full update | auto |
| T0.6 | Firmware compiles with the pinned core and libraries; the page asset is current | auto |

Not covered: tasks, queues, flash, I²C, USB and the bootloader.

## L1 Console without hardware

On the machine that will be used in the field.

| ID | Check | Expected | Kind |
|---|---|---|---|
| T1.1 | First start with internet: `diagnostics/t4rry-diag --doctor` (or `.cmd`) | sets up `.venv`; everything `ok` | manual |
| T1.2 | Same, Wi-Fi off | starts without a download attempt | manual |
| T1.3 | `--demo`, every scenario in turn (Ctrl+S) | verdicts as in the portal's popover for the same `make page-dev` scenario | manual |
| T1.4 | `--demo`, every tab, every button, a refused command in the terminal | each action answers with a toast; refusals in red with the reason | manual |
| T1.5 | `--virtual critical` (macOS/Linux), F5: *Check* and *Update* with a fresh `make build` | five steps green, `trip kept`, `counter continued` | manual |
| T1.6 | `--virtual`, a `.uf2` with another layout stamp in `diagnostics/firmware/` | refused with `would be lost: trip, settings ...` | manual |
| T1.7 | `python -m t4diag.virtual`, then `screen <port> 115200` | human mode answers `help`, `status`, `features` | manual |
| T1.8 | Windows: `t4rry-diag.cmd` first start, `--doctor`, `--demo` | as T1.1–T1.4 | manual |
| T1.9 | `make page-dev`, Einstellungen → *Service* open, close, open again; a value changed, then discarded | PIN asked each time; one save bar for every section; *Änderungen verwerfen* restores the values; *Fehlerspeicher löschen* asks for the PIN every time, *Abbrechen* clears it | manual |

## L2 Bench, Pico only

The Pico on USB, nothing else.

| Command | Runs |
|---|---|
| `make bench` | flashes, then T2.1–T2.3, T2.5–T2.8a, T2.9–T2.14, T2.16, T2.17, T2.20; T2.7a and T2.13 with prompts |
| `SOAK=60` | adds T2.4 |
| `WIPE=1` | adds T3.41 |
| `FAULTS=1` | adds the test build (about 30 min): T3.10, T3.16, T3.22–T3.29, T3.36, T3.37, T3.45, then flashes the normal image back |
| `make guide-board` | full board, step by step: commissioning on the bench, T2.8b, T2.8c, L3; `BOARD=2` for hardware2 |
| `make guide-van` | installed: commissioning in the vehicle, T3.39, T3.40, T3.49, L5 |
| `make night` | T3.17, T3.18 |

Questions come first, long unattended parts after them. A skipped step asks for the reason; `q`
stops, the next start resumes there. Reports go to `diagnostics/exports/`. Without an RTC the clock
is lost on restart: the clock parts of T3.27 and T3.29 need the full board.

| ID | Check | Expected | Kind |
|---|---|---|---|
| T2.1 | `make upload` of this firmware over the old one | `info` names the revision and protocol 1 | bench |
| T2.2 | Every command once by hand (`screen`) and once through the console | the same values, by hand as aligned text | bench |
| T2.3 | Bad input: `@` alone, `@123456789 x`, a 200-character line, `bogus`, `set reservePct abc`, `trip -1`, `mute portal 5`, `feature critical off` | each refused with its message; no restart | bench |
| T2.4 | Console polling for 1 h with the terminal tab's *show polling* on | no unanswered request, `freeHeap` stable | bench |
| T2.5 | `chime all` | ten chimes, 2 s apart, each told apart | bench |
| T2.6 | `mute acks boot`, then `portal on`; `reboot`; `portal on` | first held back, after the restart heard | bench |
| T2.7 | `feature acks off`, `reboot` | still off | bench |
| T2.7a | `wifi MyOwnPass1`, `portal off`, `portal on`; then `reboot`; then `wifi default` | the phone needs the new password, also after the restart; `default` brings the printed one back; no output shows the password | bench |
| T2.8 | Quiet hours: `feature quiet on`, `time` set to one minute before `fromHour`, a fault reminder due (with `[shunt] installed = yes` and no INA228) | reminders sound until the hour, then held back; clock set back from the console | bench |
| T2.8a | `tz` (factory `60 eu`); `time` set to 00:59:50 UTC on the last Sunday of March, `feature quiet on` with `fromHour` 3 | `nowOffsetMin` 60, then 120 after 01:00 UTC; quiet hours begin at 01:00 UTC; page and CSV show local time | bench |
| T2.8b | Quiet hours set in the portal, clock set inside them: a short press, a reminder due, `reboot`; then `feature quiet acks 0` and a press again | the press sounds, reminder and `hello` are held back, the critical alarm (T3.6) sounds; with `acks 0` the press is silent; the portal shows the saved hours | bench |
| T2.8c | Clock sync from the page: `time` set 10 s off, page open; then 5 min off; then `tz 0 fixed` | corrected within 10 min; at once; zone taken from the phone; no chime, no banner; no further writes within an hour | bench |
| T2.9 | `reboot` without a shunt reading | `counter: none`, device back within seconds | bench |
| T2.10 | `reboot bootsel` | answer, then the `RP2350` drive mounts | bench |
| T2.11 | Console update with a fresh build (same layout) | five steps green | bench |
| T2.12 | Console update with an older-layout `.uf2` | refused before anything happens | bench |
| T2.13 | Bootsel by hand: hold *BOOTSEL*, plug USB, drag `flash/T4rryOS.uf2` | runs; settings kept (same layout) | bench |
| T2.14 | The RP2350-E10 block (`0x10FFFF00`): after T2.11, `info` → `fsRegion`, a file written before the update | settings and log survive | bench |
| T2.15 | Console against a firmware without the protocol | no answer; `make upload` or Bootsel by hand | bench |
| T2.16 | Task timing: `diag` at 45 s uptime or later | no `SLOW_LOOP` this boot | bench |
| T2.17 | Clock without an RTC: `time` set | `clockValid` true, the time runs on; `RTC_WRITE` in `diag`; no clock after `reboot` | bench |
| T2.18 | No probe: `reboot` twice, 50 s each | one open `SENSOR ERROR`, no new one after the second restart | bench |
| T2.19 | `make upload` with the Pico in Bootsel (`RP2350` drive) | copied to the drive, `Pico is back on ...` | manual |
| T2.20 | `trip end` 3 s and one day ahead, then 3 s ahead | `notices` `tripSoon`, then `tripOver`, `— ·` within 15 s each; `trip 0`: empty | bench |

## L3 Bench, full board

Lab supply (12–14.4 V), shunt with a known load or source, DS18B20, RTC, the Orion remote output on
a meter. First steps 1–24 of the [commissioning](hardware.md#commissioning).

| ID | Check | Expected | Kind |
|---|---|---|---|
| T3.1 | Counter handoff: steady 5 A load, note SoC and time, *Restart* from the console | SoC continues within the I×t of the gap, still `SYNCED` | bench |
| T3.2 | Same with *Update* (bootloader ~30 s) | as T3.1 | bench |
| T3.3 | Handoff, then 11 min in the bootloader before copying | as T3.1 | bench |
| T3.4 | Handoff, then the INA228's supply interrupted during the bootloader | marked estimate, the stored register not used | bench |
| T3.5 | Power cycle with `EIN/AUS` instead of a restart | marked estimate | bench |
| T3.5b | After T3.5, the pack resting at 13.1-13.3 V for `REST_FOR_OCV_MS`; then at 12.9 V | SoC unchanged, still an estimate; at 12.9 V set from the resting voltage | bench |
| T3.6 | Critical alarm: sensor below `T_OFF` (ice water, freezer pack), bypass closed, charge current through the shunt | `— — —` every 30 s, after 10 every 5 min; `CHARGE WHILE BLOCKED` logged; hardware2: an `alarm` output is on | bench |
| T3.7 | During T3.6: `mute critical 1` | silent for a minute, an `alarm` output off, then back | bench |
| T3.8 | During T3.6: `feature critical intervalS 60` | every 60 s; set back to 30 | bench |
| T3.9 | `feature portal timeoutMin 2`, portal on, page closed | off after 2 min; back to 5 | bench |
| T3.10 | Factory reset from the console (`reset`) | as T3.41 | bench |
| T3.11 | **USB backfeed:** 12 V off at `J_PWR_SW1`, USB plugged | `+12V_BAT` and the buck output near 0 V | bench |
| T3.12 | USB plugged with 12 V on, then 12 V off and on again | no reset loop; the console reconnects | bench |
| T3.13 | Supply dip 12 → 6 V for 50 ms, then 200 ms (crank) | no restart or a clean one; never a hang | bench |
| T3.14 | DS18B20 unplugged, I²C to the INA228 interrupted, the RTC's coin cell out, each in turn | the matching fault, charging held where it must be, the console keeps answering; the probe reads again without a restart | bench |
| T3.15 | Portal and console changing settings at the same time | both answered; the last write wins; no lost field | bench |
| T3.16 | Fault log filled past 2048 records (`fault log 2100`) | oldest overwritten; `log` complete and the same twice; the portal's CSV has a row per entry | bench |
| T3.17 | **Night run** (`make night`, 10 h): the console polls every 2 s, a sample per minute | no restart, no unanswered request, `freeHeap` after the first hour not falling, or the 20 kB floor more than 30 days away | env |
| T3.18 | **Portal endurance**, same run: the computer on the device WiFi polls `/api/status` every 2 s and the page every minute | every request answered, the portal never closes | env |
| T3.19 | `portal on` / `portal off` 100 times (console loop), `freeHeap` before and after | equal within 1 KB | bench |
| T3.20 | `[ignition] installed = no`, `feature portal` at its default (on) | `ON, no effect: no ignition sense`; a short press still opens and closes the portal | bench |
| T3.21 | `[ignition] installed = yes`, `feature portal` at its default (on), `J1` pin 3 from a lab supply: above 10 V, short press, below 7 V with the page closed, again with the page open, then a short press below 7 V | above 10 V the portal opens without a chime, the press does nothing; below 7 V it closes after `timeoutMin` without a chime, but not while the page polls; the press closes an open portal (two long beeps) or opens a closed one (one short chirp); the 10 s hold still clears the PIN | bench |
| T3.22 | Watchdog: `fault hang` (PortalTask blocks), steady 5 A load through the shunt, clock set | reset after about 68 s; `resetReason` `watchdog`, `resetTask` `Portal`; one `WATCHDOG PORTAL` entry (group `firmware`); output off during the boot; SoC within I×t, still `SYNCED` | bench |
| T3.23 | Same with the hang in `loop()` (`fault loop`) | reset after 8 s; `watchdog`, task unknown; a `WATCHDOG` entry | bench |
| T3.24 | Watchdog running: `reboot`, `reboot bootsel` + copy, `make upload`, console *Update...* | each completes; `resetReason` `restart`, never `watchdog` | bench |
| T3.25 | Watchdog running: fault log filled (T3.16), then log CSV export, `log` dump over serial, `diag` export, a restart, factory reset | no watchdog reset; `log` answers within 20 s of the restart | bench |
| T3.26 | Crashes in PortalTask: `fault null` (write to address 0), `fault recurse` (stack), `fault panic` | restart within a second each; `CRASH` with `resetTask` `Portal` and a `faultPc` that `addr2line` puts on the write; `STACK OVERFLOW` (`Portal`); `CRASH` | bench |
| T3.27 | `fault null` after each of four boots, clock set | one `CRASH` entry; a second one after an hour | bench |
| T3.28 | Log CSV from the portal and from the console, and the page's *Firmware* tab, after T3.26 | column `group`; crashes only under *Firmware*, a `SENSOR ERROR` only under *Hardware*; the export button shows *Export läuft …*, then the entry count | bench |
| T3.29 | Firmware alarm: `fault null` on three boots in a row; *Alarm beenden* on the page; then three watchdog resets an hour apart with the clock set. The test build chimes every 20 s, after six every 40 s | `— · · —` every 5 min, after six every 10 min; notice on the page, `firmwareAlarm` in the status; *Alarm beenden* (no PIN) silences it and logs `FIRMWARE ALARM ACK`; the spaced resets raise it again; `mute firmware 5` and quiet hours hold it back, `feature firmware off` is refused | bench |
| T3.30 | Log with a critical entry (T3.29): *Fehlerspeicher löschen* in the portal, then Portal Wake 3× within 10 s; again with 2× and with 4× | *Lösche Fehlerspeicher …*, after 10 s *Löschen erfolgreich* and `· ·` with 3×, else *Löschen fehlgeschlagen* and `—`; the portal stays up; critical rows red | bench |
| T3.31 | `[shunt] installed = yes`, portal on (1 s tick): INA228 SDA to GND for 2 s, then for 5 s | 2 s: nothing changes; 5 s: no reading, fault chime; counting resumes after reconnect | bench |
| T3.32 | **Diagnostics export:** after a power-on, `t4rry-diag --export-diag`, then the portal's *Technische Diagnose als CSV* | both files equal apart from the header's time; a `build` row with the revision, 901 `BOOT` with count ≥ 1 and reset cause `0` | bench |
| T3.33 | **Every area once:** INA228 SDA to GND 2 s (101), INA228 unplugged 1 min (102, 103), DS18B20 unplugged (201, 202), RTC supply out as in T3.14 and power cycle (401 `2`), wrong PIN on the portal (604), `time` set (903), watchdog and crash test builds (501, 502 with address), then export | each code in the summary and in the ring, with voltage, current and temperature where known; 502's `a` is `faultPc` | bench |
| T3.34 | **Flood:** INA228 SDA held to GND for 10 min, portal on (1 s tick), DS18B20 unplugged in between, then export | at most 10 records each of `INA_READ`, `INA_LOST`, `INA_CONFIG`, their counts near the number of ticks; `TEMP_READ` and `SENSOR_ERROR` still recorded | bench |
| T3.35 | **Clear, verified:** log with a critical entry, *Fehlerspeicher löschen*, 3× Portal Wake; again with `log clear` on the console; export after each | status `clearing`, then `done` with `· ·`; the export has only `LOG_CLEARED` (902) and the current `build` | bench |
| T3.36 | **Update with changed diagnostic layout:** an image whose `dsum` size differs, console *Update...* | warns *Diagnostic records start empty*; trip, settings and counter carry over | bench |
| T3.37 | **Ring lap:** the test build, `fault diag 4500`, export | at least 3968 records, seq without gaps; no `FS_FULL` | bench |
| T3.38 | `soc 50`, then within a minute a power cycle with `EIN/AUS`; again with `sync` at 99.5 % | 50 % after the restart; after the `sync` still `SYNCED` | bench |
| T3.39 | **Drift interval:** supply at 14.0 V, under 3 A through the shunt for 3 min (full sync), console update, then `EIN/AUS` off and on | *drift interval* 0.0 days after the sync, carried over the update, `none` after the power cycle | bench |
| T3.40 | **Forget:** after T3.39, *Gelerntes vergessen* in the portal (PIN), then `status` | *unseen loss* 0 samples, *daily use* start value or fallback, last full sync unchanged; `LEARNED_FORGOTTEN` in `diag` | bench |
| T3.41 | **Wipe:** *Werkseinstellungen* without critical entries; again after T3.29 (critical entry) with 2×, then 3× Portal Wake | restart within 5 s; no PIN, default WiFi password, log empty, `diag` only `build`, `FACTORY_RESET`, `BOOT`, clock kept; with a critical entry nothing is deleted at 2×, all at 3× | bench |
| T3.42 | **Chip identity:** `diag` after the first start on the board | no `INA_CHIP`, `RTC_CHIP` or `CAN_CHIP` (the PCF8563 is not checked) | bench |
| T3.43 | hardware2, `[io]`: `charge_other` on a relay, `contact` on a switch, `voltage` on the starter battery; then the probe unplugged | `io` shows role, output and reading; without the probe the output goes off within 20 s, back on after 5 min at the earliest | bench |
| T3.44 | hardware2, `loads` in `[io]`, shunt, lab supply on the battery terminals, below 5 A: a restart; 0.2 V above the cutoff for a minute; then 13.3 V for 5 min | `io`: off for at most 40 s, then on; off; on | bench |
| T3.45 | hardware2 image with `vedirect1 = victron`, test build, `GPIO8` to `GPIO9` on the bare Pico: `fault vedirect 5` | `readings`: 13.24 V, 6.4 A, 87 W, *Bulk*; gone 10 s after the last block | bench |
| T3.46 | Shunt, lab supply on the battery terminals, below 5 A, portal off, `feature faults intervalMin 1`: 0.2 V above the cutoff for a minute; short press; then above 0.5 A into the battery. In the van: down to the reserve, once `SYNCED`, once estimated | `— ·` at once, then every minute; the press only opens the portal; silent while charging; sounds at the reserve | bench, van |
| T3.47 | Trip notices, no other fault, `feature faults intervalMin 1`: less than a day left, OK on the page; trip over, short press after the first chime; trip over in quiet hours, then quiet hours off; a trip ended with *Fahrt beenden* | notification gone after OK; the press opens the portal and ends the chimes, the notification stays; two held back, then three heard, then none; ended by hand: notification without a chime; *Einlagern* leads to the storage card, its text fits the state of charge | bench |
| T3.48 | **Back on:** no trip, clock set, *OK* on the storage card, `EIN/AUS` off for over a day, on; again after a few minutes; again with a trip running; `make upload` | `· — ·`, then `— ·`, at most three; *Willkommen zurück* with the days off, the second time without; with a trip or after a restart by software none; *Fahrt planen* and *Weiter einlagern* end it | bench |
| T3.49 | **What charges:** `[ignition] installed = yes`, shunt. Engine on; key off with shore power; shore power on past the storage target with a trusted counter, `feature faults intervalMin 1`; unplugged for 10 min without OK, plugged in again | `chargeSource` `engine`, then `shore`, `chargeLeftMin` plausible against the charge gained; *Landstrom abstecken* with at most three `— ·`, once more after plugging in again | van |

## L4 Environment

Not planned; no gate needs these rows. Before T4.1 look up the operating range of the Pico 2 W and
the Mini360 *(not verified)*.

| ID | Check | Expected | Kind |
|---|---|---|---|
| T4.1 | Heat soak: closed enclosure at 70 °C for 4 h (thermostat-controlled box, or a car in summer sun with a logger next to it) | runs throughout; at the end: portal reachable, console answers, buzzer audible, RTC correct, a log entry written | env |
| T4.2 | During T4.1, battery sensor above `T_HIGH_OFF` (45 °C) | charging held, released below 42 °C | env |
| T4.3 | During T4.1: a console update | completes; the counter handoff works hot | env |
| T4.4 | Cold: −10 °C overnight, then start | starts, `· — ·`, cold block until 8 °C | env |
| T4.5 | Inside temperature of the enclosure against ambient in T4.1 | noted; the Mini360's own heat included | env |

## L5 In the van

Commissioning steps 25–38 in [`hardware.md`](hardware.md#commissioning), plus:

| ID | Check | Expected | Kind |
|---|---|---|---|
| T5.1 | **Ground loop:** console connected, laptop first on its own battery, then on a charger fed from the van's 12 V | current unchanged, else read out on laptop battery only | van |
| T5.2 | USB reach: can the Pico's USB be reached with the unit installed? | yes, or a panel-mount extension | van |
| T5.3 | Console readout parked in the afternoon heat: faults exported, `features` checked, a mute set and ended | all works | van |
| T5.4 | Phone fallback: an Android USB-serial app on the Pico, `status` and `help` | readable in human mode | van |
| T5.5 | `set daily 10` before the first day of use, then a day of use with a *Restart* in it and `EIN/AUS` off overnight | `manual` 10 Ah; the next morning `measured`, no less than used before the restart; the portal shows *Durch Messung ersetzt* | van |

## L6 Field readiness

| ID | Check | Expected | Kind |
|---|---|---|---|
| T6.1 | Laptop: console set up and started once offline (T1.2), `--doctor` | green except "Pico on USB" | manual |
| T6.2 | A known-good `.uf2` of the running firmware in `diagnostics/firmware/` (GitHub release or `make release`) | there | manual |
| T6.3 | A USB data cable in the van | the console finds the Pico with it | van |
| T6.4 | The Serviceanleitung printed or on the phone | at hand | manual |
| T6.5 | A dry run in the van: connect, read out, export the log, restart, disconnect | under 5 minutes, nothing unexpected | van |
| T6.6 | **End of every trip:** `t4rry-diag --export-diag`, file kept with the trip's date, then `log clear` | the CSV opens; every fault code has a fix or a note before the next trip | van |
| T6.7 | **Unseen loss fitted:** export after every full sync once three `DRIFT_SAMPLE` rows exist | `FULL_SYNC` counter before within 97–100 %; *unseen loss* 0.5–6 %/month *(estimated)*, *charge efficiency* 98–100 % | van |

## Release gates

| Before | Must have passed |
|---|---|
| installing in the van | T2.1–T2.14, T3.1–T3.16, T3.19, T3.22–T3.42, T3.46 (bench), T3.47, T3.48, T2.20, commissioning 1–24, 51–54, 56–61, 63 |
| `[ignition] installed = yes` (the portal then follows the ignition) | T3.18, T3.21, T3.49, commissioning 55 |
| `CAPPING_ENABLED` `true` | commissioning 25–33 and T3.1–T3.4 |
| the trip | T3.17, T5.1–T5.3, T6.1–T6.6 |
