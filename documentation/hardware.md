# Hardware

| Version | Status |
|---|---|
| hardware0.1 | prototype with an OLED display and a temperature switch, replaced |
| **hardware1** | current board with plug-in modules, being commissioned; this file |
| hardware2 | SMD board for factory assembly, in progress: [`hardware2.md`](hardware2.md) |

Figures are measured unless marked *estimated*, *calculated* or *not verified*.

## Overview

```
  battery + ──────────────┬─────────────────────────────────┬─────────────────────────┐
                          │ 1 A fuse, J_PWR_SW1             │                         │ output +
                      ┌───┴───────────────────┐        main switch            ┌───────┴───────┐
                      │ CONTROLLER (Pico 2 W) │             │                 │ Victron Orion ├── starter battery
  on the pack ────────┤ GPIO16 → DS18B20      │      BatteryProtect           │ (isolated)    │
  Orion remote ───────┤ GPIO17 → U2 + bypass  │             │                 │ remote L/H    ├── controller U2
                      │ I2C1   → INA228       │         fuse box ── loads     └───────┬───────┘
  ignition, 1 A tap ──┤ IGN                   │             │ fuse box −              │ output −
                      │ I2C0   → DS3231       │             │                         │ chassis bond
                      └────────┬─────────┬────┘             │                         │
                               │ sense   │ GND              │                         │
  battery − ── one cable ── [SHUNT] ── busbar ──────────────┴─────────────────────────┘
```

Any charger whose remote input closes a contact works like the Victron Orion-Tr Smart shown.

## Supply

Fed from the battery's positive post, ahead of the main switch, through a 1 A fuse and
`J_PWR_SW1`. It stays on between trips so the counter keeps running: about 0.24 Ah a day
*(estimated)*. Off for winter storage.

`J1` pin 3 takes 12 V from the ignition (terminal 15) through its own 1 A fuse:

- **Supply**: `D_IGN1` and `D_REV1` feed `+12V_UNSW` from the higher side, so the controller also
  starts with an empty battery.
- **Sense**: `R12`/`R13` divide by 11 into GPIO26, below 3.3 V up to about 36 V.

## Ground

Only the shunt connects to the battery's negative post. Everything else lands on the busbar behind
it, or it bypasses the measurement.

```
pack + ──┬── main switch ── MIDI fuse 60 A ── Smart BatteryProtect ── fuse box ── loads
         ├── MIDI fuse 60 A ── Orion output +
         └── 1 A fuse ── T4rry J1 pin 1 (+12V_BAT)

Orion input −, output − ── chassis point ── chassis bond ─┐
fuse box − ───────────────────────────────────────────────┤
Smart BatteryProtect GND ─────────────────────────────────┤
Blue Smart − ─────────────────────────────────────────────┼── busbar ── shunt ── pack −
T4rry J1 pin 2 (GND) ─────────────────────────────────────┘
```

- Charger output + and controller feed sit ahead of the main switch.
- The chassis bond is the return path of the charger.
- The BatteryProtect keeps its factory bridge between `L` and `H`.
- The DS18B20 sits flat on the side of the battery case, covered with foam.
- Leads to the board: 0.5 mm², the maximum of the terminals.

## Shunt

100 A / 75 mV with separate sense screws. The INA228's offset of ±1 µV decides the size
*(estimated from the data sheet)*:

| Shunt | µV/A | Offset | Drift per month on 100 Ah |
|---|---|---|---|
| **100 A / 75 mV** | **750** | **±1.3 mA** | **±1 %** |
| 200 A / 75 mV | 375 | ±2.7 mA | ±2 % |
| 500 A / 50 mV | 100 | ±10 mA | ±7 % |

7.5 W at 100 A. Twist the sense leads and keep them away from power cables. Positive current is
charging; swapped leads at `J_SHUNT1` invert the sign.

## Charger remote

The Orion's remote closes below 500 kΩ between `L` and `H`. `U2` is a photo-MOSFET relay
(AQY212EH or TLP222A), isolated and bidirectional; `R10` sets about 4.4 mA. Not a PC817C: reversed
`L`/`H` can destroy it.

## Bypass switch

Two-pole switch on `J_BYPASS1`:

| Pin | Net | Role |
|---|---|---|
| 1, 2 | `REMOTE_A`, `REMOTE_B` | parallel to the output of `U2` |
| 3, 4 | `BYPASS_SENSE`, `GND` | reports the switch to GPIO11 |

It releases the charger without supply or firmware, for a battery too empty to run the controller.
There is no temperature protection then, so the firmware warns: `· · —` every 15 min, `— — —`
every 30 s at a harmful temperature. The poles must be separate contacts: `U2` isolates the remote.

## Parts of hardware1

Complete list: `hardware/hardware1/pcb/BOM.csv` (`make bom`).

| Part | Type | Function |
|---|---|---|
| `U2`, `R10` | AQY212EH, 470 Ω | charger remote |
| `BZ1`, `Q1`, `R11`, `D1` | active buzzer 12 mm, BC337, 1 kΩ, 1N4148 | buzzer on 5 V |
| `J_INA1` | Adafruit 5832 | INA228 |
| `J_RTC1` | Adafruit 5188 | DS3231 |
| `R2`, `R3`, `C1`–`C3` | 10 Ω, 100 nF, 10 nF | filter for the shunt sense |
| `R4` | 100 Ω | battery voltage, tapped at `J1` |
| `D_REV1`, `D_IGN1` | SB560 | reverse polarity, OR of both feeds |
| `D_TVS1` | 1.5KE18A | clamp ahead of the buck |
| `C5`–`C7` | 100 µF 105 °C, 1 µF, 100 nF | input |
| `D_5V1` | 1N5819 | buck to VSYS; keeps USB from feeding the 12 V side |
| `R12`, `R13`, `C8` | 4.7 kΩ, 470 Ω, 100 nF | ignition divider |
| `TP1`, `TP2` | | buck output, GND |

`D_TVS1` clamps at 25.2 V, below the 26 V maximum of the buck's MP2307, and stands off 15.3 V. A
15A conducts at 14.3 V, a 20A clamps at 27.7 V. Unidirectional: band to `+12V_UNSW`.

Fit `D_5V1` only after the buck is set to 5.0 V at `TP1` (step 2). VSYS then sits near 4.6 V.

### Pin map

| GPIO | Pico pad | Net | Connector | Device |
|---|---|---|---|---|
| 4 | 6 | `SDA0` | `J_RTC1.4` | DS3231 |
| 5 | 7 | `SCL0` | `J_RTC1.3` | DS3231 |
| 6 | 9 | `SDA1` | `J_INA1.3` | INA228 |
| 7 | 10 | `SCL1` | `J_INA1.4` | INA228 |
| 11 | 15 | `BYPASS_SENSE` | `J_BYPASS1.3` | bypass pole 2, `INPUT_PULLUP` |
| 16 | 21 | `ONEWIRE` | `J_DS18B20.2` | DS18B20 |
| 17 | 22 | `CHARGE_EN` | `R10` to `U2` | Orion remote |
| 18 | 24 | `BTN` | `J_BTN1.1` | button, `INPUT_PULLUP` |
| 19 | 25 | `BUZZER` | `R11` to `Q1` | buzzer driver |
| 26 | 31 | `IGN_SENSE` | `R12`/`R13` from `J1.3` | ignition, ADC0 |

Free: GPIO 0–3, 8–10, 12–15, 20–22, 27–28. GPIO 23–25 and 29 belong to the WiFi chip.

### Modules

**INA228 (Adafruit 5832).** `VBUS` jumper on the back open. Remove the 15 mΩ shunt (`R015`) before
soldering the module in; `VIN+` to `VIN−` then reads open. Use an iron: hot air moved the chip on
one module. The firmware accepts only an INA228; clones may carry an INA226, which has no charge
register.

**DS3231 (Adafruit 5188).** CR1220 primary cell, no charging circuit. Insert it before soldering:
the holder is on the underside.

### Enclosure

PETG, `hardware/hardware1/enclosure/`. No aluminium: it shields the antenna.

## Commissioning

First `make joints`: every solder joint checked against its ring (continuity, unpowered). Then on
the bench, `D_5V1` left out until step 2:

| # | Check | Expected |
|---|---|---|
| 1 | `diag` after 1 min uptime (T2.16) | no `SLOW_LOOP` this boot |
| 2 | Buck output at `TP1`/`TP2`, `D_5V1` not fitted | 5.0 V; then solder in `D_5V1` (band on the square pad), VSYS (Pico pin 39) about 4.6 V |
| 3 | Idle current in the 12 V feed, portal down | ≤ 15 mA *(estimated)*; if higher, lift one leg of `D_5V1`, replace a Mini360 drawing over 3 mA alone, compare a `freq=50` build (no WiFi there) |
| 4 | Idle current before the first portal start and after its timeout | the same, else the CYW43 stays powered |
| 5 | Short button press | one chirp, WiFi appears, page loads, a trip survives a reboot; page closed: two long chirps after 5 min, network gone; page untouched: `pausiert` after 3 min, then the same |
| 6 | Button held 10 s, bypass on, ignition off | three short chirps, PIN cleared, default WiFi password, settings kept, portal not toggled; bypass off or ignition on: one long beep |
| 7 | Power-up | `· — ·`; with the clock set and no trip then `— ·` |
| 8 | `make upload` with only the Pico on USB | port or `RP2350` drive found, flashed |
| 9 | Portal on an iPhone and an Android phone at `http://<hostname>.local`, else `192.168.42.1` | page loads; a brief `https` attempt first is normal |
| 10 | Both QR codes in the printed manual | one joins the WiFi, one opens the page |
| 11 | "Zum Home-Bildschirm" on the iPhone | the icon, opens without the browser bar |
| 12 | Page open: phone out of WiFi range and back; then its screen off for a minute | `keine Verbindung`, greyed out, reloads by itself, `Wieder verbunden`; after the screen: `verbinde …` until the first reading, no reload |

Ignition input, second supply on `J1` pin 3:

| # | Check | Expected |
|---|---|---|
| 13 | `J1` pin 1 open, 12 V on pin 3 only | device starts (`· — ·`) |
| 14 | 12 V on pin 1 only, pin 3 open | pin 3 below 0.1 V, else `D_IGN1` is reversed or shorted and back-feeds terminal 15 |
| 15 | `[ignition] installed = yes`, reflashed; pin 3 raised slowly from 0 V, then lowered | `Zündung an` near 10 V, `aus` below 7 V; off: `Laden pausiert: Zündung aus`, `J_REMOTE1` open |
| 16 | `starterV` in `/api/status` against a multimeter on pin 3 at ~12 and ~14 V | within about 0.3 V *(not verified)* |

Then back to `no` until step 25: the open input reads as off and blocks charging.

From here `[shunt] installed = yes`, reflashed; `CAPPING_ENABLED` stays `false`. The page shows
*Ladezustand unbekannt* until the first full charge, or 2 h at rest below 13.05 V or above 13.35 V.

| # | Check | Expected |
|---|---|---|
| 17 | INA228 against a multimeter at ~1 A, ~10 A and near zero | agreement; offset with the shunt open recorded; state of charge *unbekannt* |
| 18 | `getCharge()` delta against `I × t` over 10 min of steady load | agreement |
| 19 | Clock set from the portal, supply off for an hour | time still correct |
| 20 | Supply at 14.0 V, load below 3 A (no 14 V supply on the bench: in the van, step 32) | snaps to 100 % after 3 min, once |
| 21 | Run to ~60 %, power off and on | value returns, marked estimated |

In the vehicle:

| # | Check | Expected |
|---|---|---|
| 22 | A load switched on | current negative, else the `J_SHUNT1` leads are swapped |
| 23 | Current against a clamp meter on the battery cable, engine off and running | agreement; a difference with the engine running means a path past the shunt |
| 24 | Device off (`EIN/AUS`), engine running | the Orion does not charge *(not verified)* |
| 25 | Terminal-15 slot (15 if empty, else 13) metered (0 V key off, 12 V key on), fuse tap with 1 A to `J1` pin 3, `[ignition] installed = yes`, reflashed | `Zündung` in the status popover follows the key |
| 26 | Key off, nothing else blocking | `Laden pausiert: Zündung aus`; VictronConnect shows the Orion off by remote |
| 27 | 1 A fuse of the leisure feed pulled, ignition on | device starts (`· — ·`), portal reachable; fuse back in |
| 28 | Bypass closed at room temperature during the on-delay | banner, `· · —` at once, no log entry |
| 29 | Bypass closed with the sensor below `T_OFF` or unplugged | `— — —` every 30 s and a `CHARGE WHILE BLOCKED` entry |
| 30 | BatteryProtect cutoff from VictronConnect entered in the portal | reserve comfortably above it |
| 31 | `Gerät läuft seit` noted, then ignition on, crank, drive, ignition off | uptime kept counting. Otherwise see `resetReason` in `info`: `watchdog` is a hung task (step 51); `power` or `brownout` disables capping until the next full charge |
| 32 | Charged to full | syncs by itself, else `CHARGED_VOLTAGE` or `TAIL_CURRENT_A` is wrong |
| 33 | Two to three weeks of use | 100 % at every full charge; plausible `stärkster Tag · N Ah/Tag` after a day of use, unchanged after three weeks parked |

With the [diagnostics console](../diagnostics/README.md) on the Pico's USB port:

| # | Check | Expected |
|---|---|---|
| 34 | `diagnostics/t4rry-diag --doctor`, then the console | nothing missing; the start screen names firmware revision and protocol t4/1 |
| 35 | *Play all* (Control) | ten chimes, each told apart |
| 36 | Run to ~60 %, *Restart* from the console | same state of charge within 0.5 %, still `SYNCED` *(not verified yet)* |
| 37 | Firmware update from the console with a fresh `make build` | five steps green, `trip kept`, `counter continued` |
| 38 | `mute bypass 1`, bypass opened and closed again at room temperature | `· · —` held back (grey in the console's events) |
| 39 | First flash with `make upload` | `info` names revision and protocol 1; settings entered |
| 40 | Console update offered a `.uf2` with another layout stamp | refused with `would be lost: ...`; `info` unchanged |
| 41 | Bootsel by hand: hold `BOOTSEL`, plug USB, drag `flash/T4rryOS.uf2` onto `RP2350` | runs; trip and settings kept; state of charge estimated |
| 42 | During step 29: `feature critical off`, then `mute critical 1`, then `feature critical intervalS 60` | refused; silent for a minute; every 60 s; back to 30 |
| 43 | `feature quiet on`, clock set one minute before `fromHour` with `time`, bypass closed | the reminder sounds before the hour, not after it; clock set back |
| 44 | `feature portal timeoutMin 2`, portal on, page closed | off after 2 min; back to 5 |
| 45 | Factory reset from the console (`reset`) | as step 63 |
| 46 | Restart, then 11 min in the bootloader before copying; and once with the INA228 unplugged during the bootloader | the first continues exactly, the second is estimated |
| 47 | `EIN/AUS` off, USB plugged: voltage on `+12V_BAT` and at the buck output (`TP1`) | both near 0 V; the Pico runs from USB |
| 48 | Console connected in the van, laptop on its battery, then on a charger from the van's 12 V | current unchanged, else the laptop's ground bypasses the shunt: read out on battery only |
| 49 | WiFi password changed in the portal, portal off and on | only the new password joins; `info` → `wifiCustom` `true` |
| 50 | Then the button reset (step 6), and once more with `reset` on the serial port | the printed password joins after the next portal start |
| 51 | Watchdog: test build with one task stuck (T3.22), steady load, clock set | reset after about 68 s, charge output off during the boot; `resetReason` `watchdog`, `resetTask` and the `WATCHDOG <task>` entry name the task; state of charge within I×t, still `SYNCED` |
| 52 | Watchdog running: `reboot`, `reboot bootsel` and copy, `make upload`, console *Update...*; then a full fault log exported and a factory reset (T3.24, T3.25) | each completes; `resetReason` `restart`, never `watchdog`; no reset during the log work |
| 53 | `portal on` / `portal off` 100 times from the console, `freeHeap` before and after (T3.19) | equal within 1 KB |
| 54 | `features` while `IGN_SENSE_INSTALLED` is `false` (T3.20) | portal: `ON, no effect: no ignition sense`; the button still opens and closes the portal |
| 55 | In the van after step 25: key on, short press, key off with the page closed, again with the page open, then a short press with the key off (T3.21) | as T3.21 |
| 56 | Crash test builds (T3.26–T3.28): a null-pointer write, a stack overflow, a crash at every boot | restart within a second, one log entry each under *Firmware* (`CRASH`, `STACK OVERFLOW`), a crash loop one an hour; the CSV has the `group` column |
| 57 | Firmware alarm (T3.29): three crashes in a row, then *Alarm beenden* in the portal | `— · · —` every 5 min and the notice on the page; then silent, `FIRMWARE ALARM ACK` in the log |
| 58 | INA228 read glitch (T3.31), `SHUNT_INSTALLED` `true`, portal on: SDA to GND for 2 s, then for 5 s | 2 s: nothing changes; 5 s: no reading, fault chime, counting resumes after release |
| 59 | After step 21 (marked estimated), pack at rest for 2 h at 13.1–13.3 V, then at 12.9 V (T3.5b) | value kept, still estimated; at 12.9 V set from the resting voltage |
| 60 | Diagnostics (T3.32–T3.35): export after installation, file it as the baseline, then `log clear` | `BOOT` and `build` rows, no fault code; then only `LOG_CLEARED` |
| 61 | `soc 50` from the console, at once `EIN/AUS` off and on (T3.38) | 50 %, marked estimated |
| 62 | Unseen loss (T3.39, T6.7): first full sync in the van, a console update, the next full sync 7 days or more later | *drift interval* carried over the update; then `DRIFT_SAMPLE` in `diag` and 1 sample under *unseen loss* |
| 63 | After the bench tests, before installing: *Werkseinstellungen* (T3.41), then PIN, WiFi password and settings anew | empty fault log, `diag` only from this restart on |

All checks: [`test-plan.md`](test-plan.md).

`CAPPING_ENABLED` goes to `true` only after step 33: with a wrong counter it can leave the
battery flat.
