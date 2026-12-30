# Firmware

Board and wiring: [`hardware.md`](hardware.md).

## Layout

```
t4rryos/src/
├── Config.h        pins, thresholds, timings
├── DefaultConfig.h UserConfig.h (generated) wins over it
├── Settings.h      stored settings, SETTING_SPECS
├── IpcTypes.h      queue payloads and handles
├── System          queues, tasks, watchdog, reset cause
├── logic/          no hardware, host tested
├── drivers/        DS3231, PCF8563, MCP2515
├── tasks/          one FreeRTOS task each, owns its hardware
├── adapters/       devices on the connectors of hardware2; own/ is git-ignored
├── api/            status record and actions, shared by portal and serial port
└── portal/         HTTP routes, generated page
```

Arduino only compiles subfolders of `src/`. `logic/` includes neither FreeRTOS nor `IpcTypes.h`.

## Configuration

`make setup` writes `t4rryos.conf` (git-ignored); `tools/config.py` checks it and writes
`UserConfig.h`. Without the file the defaults of `t4rryos.example.conf` apply; tests and
`make release` always use them. The page is built with the same values: defaults into
`PageAsset.h`, your own into `PageAssetLocal.h`.

`[board] version` becomes `BOARD_REV`, tested with a plain `if`, so every compile checks both
boards. The image carries `T4BOARD:<n>`, `info` sends `boardRev`; the console warns when they
differ. A wrong image does no harm: hardware1 leaves the extra pins unconnected, the outputs of
hardware2 stay off. `make release` builds one image per board.

LiFePO4, 12 V only. Trip, reserve, storage target, PIN and WiFi password are stored on the device.

## Tasks

| Task | Prio | Stack | Owns |
|---|---|---|---|
| `ChargeControlTask` | 5 | 1024 | DS18B20, charge output, `IO1`–`IO4`, ADC |
| `BatteryTask` | 4 | 1024 | I2C1, INA228 |
| `PortalTask` | 3 | 4096 | button, buzzer, WiFi, web server |
| `SerialCmdTask` | 2 | 3072 | `Serial` |
| `PortsTask` | 2 | 2048 | UART1, SPI0 with the MCP2515; hardware2 only |
| `FlashLogTask` | 1 | 2048 | LittleFS, I2C0, RTC |

Each hardware resource has one owner; data crosses only through queues. A LittleFS write halts
the other core, so ChargeControl and Battery never wait for FlashLogTask.

## Queues

| Queue | Payload | Direction | Pattern |
|---|---|---|---|
| `stateQueue` | `SharedControlState` | ChargeControl → others | overwrite/peek |
| `batteryStateQueue` | `BatteryState` | Battery → others | overwrite/peek |
| `ioStateQueue` | `IoState` | ChargeControl → Serial | overwrite/peek; empty on hardware1 |
| `readingsQueue` | `ReadingsState` | Ports → Portal, Serial | overwrite/peek; empty without an adapter |
| `clockQueue` | `ClockState` | FlashLog → others | overwrite/peek |
| `settingsStateQueue` | `SettingsState` | FlashLog → others | overwrite/peek |
| `settingsUpdateQueue` | `SettingsUpdate` | Portal, Serial → FlashLog | send/receive; under `settingsLock`, each built on the last queued (`PendingSettings`) |
| `learnedUpdateQueue` | `LearnedUpdate` | Battery → FlashLog | send/receive |
| `clockSetQueue` | `ClockSet` | Portal, Serial → FlashLog | send/receive |
| `socOverrideQueue` | `SocOverride` | Portal, Serial → Battery | send/receive |
| `socPersistQueue` | `SocPersistRequest` | Battery → FlashLog | fire and forget |
| `socLoadQueue` | `SocPersistRequest` | FlashLog → Battery | once at boot |
| `logRequestQueue` | `PendingLogEvent` | anyone → FlashLog | fire and forget |
| `logCmdQueue` | `LogCmd` | Portal, Serial → FlashLog | send/receive |
| `logDumpLineQueue` | `LogDumpEntry` | FlashLog → Serial | send/receive |
| `logJsonQueue` | `LogDumpEntry` | FlashLog → Portal | send/receive |
| `portalActiveQueue` | `bool` | Portal → others | overwrite/peek |
| `chirpQueue` | `ChirpRequest` | anyone → Portal | send/receive |
| `portalCmdQueue` | `bool` | Serial → Portal | send/receive |
| `muteCmdQueue` | `MuteCmd` | Serial → Portal | send/receive |
| `muteStateQueue` | `MuteState` | Portal → Serial, ChargeControl | overwrite/peek |
| `serialEventQueue` | `SerialEvent` | Portal → Serial | fire and forget |
| `handoffQueue` | `bool` | Serial → Battery | overwrite |
| `handoffDoneQueue` | `HandoffResult` | Battery, FlashLog → Serial | overwrite |
| `diagQueue` | `DiagNote` | anyone → FlashLog | fire and forget, drops counted |
| `diagSerialQueue` | `DiagDumpLine` | FlashLog → Serial | send/receive |
| `diagPortalQueue` | `DiagDumpLine` | FlashLog → Portal | send/receive |
| `logClearResultQueue` | `LogClearResult` | FlashLog → Portal, Serial | overwrite/peek |

## State of charge

BatteryTask reads the change of the INA228's 40-bit `CHARGE` register every 10 s. The register is
never reset. The first read after a start is the baseline; a failed read is covered by the next.

**Full sync**: at least `CHARGED_VOLTAGE` and less than `TAIL_CURRENT_A` (3 % of the capacity)
for `CHARGED_DETECT_MS` sets 100 %. A charger that stays below that voltage never syncs.

**Resting voltage** gives the first value after a cold start. After `REST_FOR_OCV_MS` at rest it
corrects a stale counter; a mismatch with a trusted one marks it stale. LiFePO4 is flat between 20
and 90 %: inside that band the value is unknown. A stale counter never holds charging back.

**Unseen loss** (`logic/SocDrift`): `r` per day (self-discharge, BMS, sensor offset), `k` per Ah
charged. Between two full syncs the counted net is `r · days + k · charged`. A least-squares fit
over the last `DRIFT_SAMPLES` intervals, pulled towards the priors, gives both. `r` comes off the
counter every tick, `1 − k` is the charge efficiency.

## Charge target

```
counter not synced, stale or implausible   100 %
charge fully now                           100 %
no trip                                    storage target
trip, 14 days without sync                 100 %, in the last 3 days of the trip after 17
trip                                       days × daily use + reserve, at least the storage target
```

Daily use is the highest of the last seven days of use; days below 3 Ah do not count. Capping
needs `SHUNT_INSTALLED` and `CAPPING_ENABLED`.

`logic/StorageGate` blocks at the target and releases 5 points below it, 1 point with the
ignition on. A target of 100 % never blocks: the BMS has to balance and the counter to sync.

The charge output needs temperature, storage gate and ignition. Once off it stays off for
`MIN_OFF_MS`. Ignition: on at 10 V, off below 7 V.

## What is charging

`logic/ChargeSource` names the charger from the current, the ignition and the bypass. The status
reports it as `chargeSource`, with `chargeLeftMin` to the target at this current; without a trip to
the storage target. `capping` says whether the firmware holds a target at all.

| `chargeSource` | When |
|---|---|
| `none` | at most 0.5 A into the battery |
| `engine` | ignition on |
| `shore` | ignition off |
| `unknown` | no ignition input, bypass closed, or `charge_other` in `[io]` |

Another charger, for example solar over VE.Direct, is a row in `CHARGE_SOURCES`.

## IO1–IO4

hardware2, one role per terminal from `[io]`. `logic/IoRoles` decides, ChargeControlTask switches.
The outputs are off through boot, crash and update.

| Role | Terminals | On when |
|---|---|---|
| `charge_other` | all | temperature and storage gate allow charging |
| `charge_engine` | all | also the ignition; needs `[ignition] installed = yes` |
| `loads` | all | the reserve is not reached; needs `[shunt] installed = yes` |
| `alarm` | all | the critical alarm is on, also in quiet hours; only `mute` silences it |
| `voltage` | `IO1`, `IO2` | input, 0–36 V |
| `contact` | all | input, on at 12 V |

Every charge output keeps its own `MIN_OFF_MS`. `charge_*` only suits chargers that run with the
contact closed; an inverted one would charge whenever the device is off.

`loads` (`logic/LoadShed`): off below the reserve, on 5 points above it. Without a trusted counter:
off with the BatteryProtect warning, on after 5 min above 13.2 V *(thresholds not verified)*.
Without a reading: unchanged. After a start: off until the counter is known, at most 40 s, then on
unless the reserve is reached. It does not replace the BatteryProtect.

The input reads the terminal back: on and still at 12 V is `IO_OVERLOAD`, off and near 0 V is
`IO_NO_LOAD`. Both are only recorded. A tick takes up to 10 s, 0.3 s with the portal open. `io`
lists the terminals.

## Adapters

An adapter turns a device's data into readings. They are only displayed; neither the counter nor
an output uses them.

| Connector | Setting | Adapter |
|---|---|---|
| `VE.DIRECT 1` | `vedirect1` | `victron`: MPPT, BMV, SmartShunt, Orion XS *(no device tested)* |

Your own: `t4rryos/src/adapters/own/<name>.cpp` and `vedirect1 = <name>`. It includes only
`../Adapter.h`:

```cpp
#include "../Adapter.h"

static const Reading readings[] = {{"level", "Wassertank", "%", 0, nullptr}};

static void onByte(uint8_t, uint8_t byte, uint32_t, Readings& out) { out.set(0, byte); }

extern const SerialAdapter tankAdapter;     // <name>Adapter
const SerialAdapter tankAdapter = {readings, 1, 9600, onByte};
```

- At most 10 readings. One not set again within 10 s disappears.
- `onByte` returns within 5 ms: no `delay`, no heap, no pins.
- The watchdog restarts a hanging adapter; charge control runs on until then. After three program
  resets in a row the adapters stay off until the next normal restart (`ADAPTERS_OFF`).
- No memory protection: a stray write can crash the device.
- The interface may change until CAN uses it too.

`logic/VeDirect` checks the checksum and skips HEX messages. Flash writes and the DS18B20 can cost
a block; the next follows a second later.

`GET /api/readings` and `readings` also list the `voltage` and `contact` inputs. The page shows
them under *Anschlüsse*, hidden while empty.

## Portal

Access point with one page, up to four clients, closed after five minutes without a request. It
opens with the ignition or a short press of Portal Wake. Until then WiFi stays uninitialised: the
radio alone draws about 15 mA.

`portal/build.py` inlines everything into one gzipped page. `js/blocks.js` builds steppers, PIN
fields and buttons from data attributes; `js/spec.js` is generated from `SETTING_SPECS`.

| Route | |
|---|---|
| `GET /api/status` | every reading |
| `GET /api/readings` | connectors and inputs of hardware2 |
| `GET /api/target?days=` | charge target for a trip |
| `GET /api/log`, `/api/log.csv`, `/api/diag.csv` | newest 20 entries (`grp=`), all entries, diagnostics |
| `POST /api/trip` | `days` (0 ends it, with a notice) or `endUnix` |
| `POST /api/notice` | `name`: answers a [notice](#notices) |
| `POST /api/settings`, `/api/wifi` | with `pin` |
| `POST /api/action` | `sync`, `clearlog`, `forget`, `wipe` with `pin`; `full`, `save` (the charge, before switching off), `ackfw` without |
| `POST /api/time` | clock and time zone from the phone |
| `POST /api/pin` | set, check or change; five misses lock it for a minute |

The manual sync is refused below 13.3 V.

Portal Wake held for 10 s with the bypass on and the ignition off clears the PIN and restores the
default WiFi password.

## Clock

`drivers/Rtc` looks for a DS3231 (0x68), then a PCF8563 (0x51), and retries for 3 s: the PCF8563
is silent until its crystal runs. Its clock output is switched off to spare the cell. Without an
RTC the clock runs from `millis()` until the next restart. The page sets it from the phone.

Time is stored as UTC; quiet hours and displayed times use the stored zone with European summer
time. The day of use rolls at 00:00 UTC.

## Serial protocol t4/1

USB CDC, one request per line, at most 96 characters, case-insensitive. No PIN: the cable counts
as physical access.

| Line | Meaning |
|---|---|
| `status` | typed by a human, answered as text |
| `@7 status` | from a program, every answer line carries the id (1–8 letters or digits) |
| `@7+ {...}` | one list item |
| `@7 {"ok":true,...}` | final line, one per request |
| `@7 {"ok":false,"code":409,"error":"..."}` | refusal, HTTP-style code |
| `! {"event":...}` | unsolicited: `chime`, `portal`, `pinCleared`, `boot` |

`help` lists the commands (`SERIAL_COMMANDS`). Only SerialCmdTask writes to the port.

## Chimes

The device chimes for two reasons only: the page asks for an action, or someone is at the device
(press, power-up). What passes by itself, such as a warm battery, stays silent.

| Pattern | Meaning | Repeats | Priority |
|---|---|---|---|
| `— — —` | **charging at a harmful temperature** | every 30 s, then every 5 min | 1 |
| `— · · —` | the firmware keeps restarting | every 5 min, after six every 10 min | 2 |
| `· · —` | bypass closed, temperature harmless | at once, then every 15 min | 3 |
| `— ·` | look at the page: charge or fault | every 60 min; low battery until it charges, a fault until a short press, which also opens the portal; a trip notice every 30 min, three times | 3 |
| `·` / `— —` | portal opened / closed at the device | once | 4 |
| `· ·` / `—` | press accepted / refused | once | 4 |
| `· · ·` | PIN cleared | once | 4 |
| `— · —` | access point did not start | once | 4 |
| `· — ·` | powered up; without a trip `— ·` follows once the clock is set | once | 4 |

Only the highest due chime plays. Each group (`logic/Features`) has a stored switch and a mute
that ends with a restart; critical and firmware alarm can only be muted. Quiet hours hold back
everything but priority 1 and presses at the device.

`— ·` stands for: at the reserve (an estimate counts), near the BatteryProtect cutoff, implausible
counter, no shunt reading, temperature sensor error, no first full charge after 7 days, a trip
notice. A new one sounds at once.

### Notices

A notice is a notification on the page with a few chimes that bring the user there. Its row in
`NOTICES` (`logic/Notices.h`) holds the chime, how often, how far apart, when it stands and what an
answer stores; `portal/js/notices.js` its buttons, `js/texts.js` its texts. The status lists the
standing ones in `notices`, separated by commas; `POST /api/notice` answers one.

| Notice | Stands | An answer |
|---|---|---|
| `poweredOn` | the power came on and no trip is running; takes the place of `tripOver` and `tripEnded` | until the next power-up; ends a trip from before |
| `unplugShore` | no trip, trusted counter, at the storage target on shore power, which nothing switches off | until the charger was unplugged for 10 min, the ignition came on or the charge fell 5 points |
| `tripSoon` | a day or less left; not for a trip planned for one day | sets `tripDays` to 1 |
| `tripOver` | the end has passed | ends the trip |
| `tripEnded` | ended by hand on the page; no chime; `tripDays` 0 with `tripEndUnix` kept | clears `tripEndUnix` |

It stops chiming when its count is used up, after a press, or once answered. A chime held back does
not count, a fault's chime of the same pattern does. `faults intervalMin` shortens the interval if
it is below the notice's. The notification stays until it is answered. The answers to a trip
survive a restart; the count, a press, `poweredOn` and the answer to `unplugShore` do not. Without a clock no notice stands.

### Storage mode

Without a trip the page shows a card that only a new trip removes (`parkedHtml` in
`js/notices.js`). It is no notice: nothing chimes. It says how far the battery charges, what is
charging, and by the state of charge what to do before months of standing (`parkingText`):

| State of charge | Text |
|---|---|
| storage target ± 15 points | over four weeks: main switch and device off. *OK* stores the charge at once |
| above | run the loads, for how long: down to the storage target, at most to the lower edge, on the strongest day's use, rounded down. No figure without a trusted counter and measured use |
| below, at least 35 % | charge first; while charging, how long |
| unknown | below 13.05 V charge first, otherwise switch off; while charging or without a reading: look again |

After a power-up the counter is an estimate, so the battery charges to 100 % once, with or without
a trip. `offDays` counts from the last stored charge: without *OK* that can be days before the
switch-off.

## Watchdog

Every task calls `System::heartbeat` per loop. `loop()` feeds the watchdog while all have beaten
within 60 s; otherwise it notes the silent task in a scratch register, and the chip resets 8 s
later. Crash, stack overflow and out of memory note their cause too and restart at once.

Abnormal resets go into the fault log, the same cause at most once an hour. Three program resets
in a row, or three firmware entries within seven days, raise the firmware alarm until it is
acknowledged.

## Restarts and updates

Before a planned restart BatteryTask stores the charge and the raw `CHARGE` register in
`/soc.bin`; the INA228 keeps counting. The next boot continues from the register if the chip kept
its power (`SHUNT_CAL` is `0x1000` after a power-up). Otherwise the stored charge applies, marked
as an estimate.

A `.uf2` only writes the program region. Every image carries a layout stamp (`T4LAYOUT`) with the
magic and size of each stored file; the console refuses an update that would lose data. Changing
`Settings`, `LearnedState`, `SocFile`, `LogRecord` or `LogMeta` changes the stamp.

## Files on the device

| File | Content |
|---|---|
| `/config.bin` | settings and learned values, each block with its own size |
| `/soc.bin` | charge, register, open drift interval; every 1 %, at most every 10 min |
| `/wifi.bin` | own WiFi password; missing or damaged: the default |
| `/log/` | fault log, 2048 entries, 64 per file |
| `/diag/` | diagnostic summary and ring |

With a critical entry in the log (sensor error, charge while blocked, crash, watchdog), clearing
it or a factory reset from the portal takes three presses of Portal Wake within 10 s.

## Diagnostic records

`Diag::note(code, a, b)` works from any task and never blocks. One summary row per code (count,
first, last, min, max), plus a ring of 4096 records with the readings of that moment: the first ten
per code and boot, then one an hour. Export: `t4rry-diag --export-diag`.

The first digit is the area: 1 INA228 and charge, 2 temperature and supply, 3 flash,
4 clock, 5 firmware, 6 portal and console, 7 connectors of hardware2, 9 info. Append only. Files: 1 `/soc.bin`,
2 `/config.bin`, 3 `/wifi.bin`, 4 log record, 5 log meta, 6 ring, 7 summary. Queues:
1 diag, 2 log request, 3 soc persist, 4 learned update, 5 chirp, 6 serial event. Tasks:
0 Charge, 1 Battery, 2 Portal, 3 Serial, 4 FlashLog, 5 Ports.

| Code | Name | Severity | a | b |
|---|---|---|---|---|
| 101 | `INA_READ` | warn | failed reads: 1 V + 2 I + 4 charge | failures in a row |
| 102 | `INA_LOST` | fault | failures in a row | - |
| 103 | `INA_CONFIG` | fault | 1 boot / 2 retry | - |
| 104 | `COUNTER_START` | info | 0 no file / 1 register / 2 stored minus unseen loss | register unused: 1 not saved + 2 other boot + 4 INA lost power + 8 INA out |
| 105 | `STEP_REJECTED` | fault | step mAh | limit mAh |
| 106 | `SOC_FILE` | warn | 1 missing / 2 unreadable | - |
| 107 | `DRIFT_SAMPLE` | info | counted in minus out mAh between full syncs | hours |
| 108 | `DRIFT_CHARGED` | info | counted in 0.1 Ah | samples stored |
| 109 | `DRIFT_FIT` | info | unseen loss mAh per day | charge loss ppm |
| 110 | `FULL_SYNC` | info | counter before 0.1 % | hours since last sync (0 unknown) |
| 111 | `OCV_CHECK` | info | counter 0.1 % | resting voltage 0.1 % |
| 112 | `OCV_REINIT` | info | before 0.1 % | after 0.1 % |
| 113 | `SOC_IMPLAUSIBLE` | fault | - | - |
| 114 | `SOC_SET` | info | set to 0.1 % | 1 marked synced |
| 115 | `BATTERY_LOW` | warn | - | - |
| 116 | `SOC_UNSYNCED` | warn | - | - |
| 117 | `SOC_CLAMPED` | info | cut uAh | 0 empty / 1 full |
| 118 | `BP_WARNING` | warn | voltage mV | cutoff mV |
| 119 | `CURRENT_HIGH` | warn | current cA | - |
| 120 | `INA_CHIP` | fault | manufacturer ID | device ID |
| 201 | `TEMP_READ` | warn | reading 0.01 C | failures in a row |
| 202 | `SENSOR_ERROR` | fault | - | - |
| 203 | `HIGH_TEMP` | warn | temperature 0.01 C | - |
| 204 | `COLD_BLOCK` | info | temperature 0.01 C | - |
| 210 | `CHARGE_WHILE_BLOCKED` | fault | temperature 0.01 C | - |
| 211 | `BYPASS_CLOSED` | warn | - | - |
| 212 | `CHARGE_OUTPUT` | info | 1 on / 0 off | block reason |
| 230 | `BROWNOUT` | fault | - | - |
| 301 | `FS_WRITE` | fault | file | bytes written (-1 not opened) |
| 302 | `FS_READ` | warn | file | bytes read (-1 not opened) |
| 303 | `FS_MOUNT` | fault | - | - |
| 304 | `FS_FULL` | warn | used KB | total KB |
| 401 | `RTC_READ` | warn | 1 bus / 2 time lost | - |
| 402 | `RTC_MISSING` | fault | - | - |
| 403 | `RTC_WRITE` | fault | - | - |
| 404 | `CLOCK_JUMP` | warn | RTC minus expected s | - |
| 405 | `RTC_CHIP` | fault | status register | temperature registers |
| 501 | `WATCHDOG` | fault | task | - |
| 502 | `CRASH` | fault | faulting address | task |
| 503 | `STACK_LOW` | warn | task | free bytes |
| 504 | `HEAP_LOW` | warn | free bytes | - |
| 505 | `QUEUE_FULL` | warn | queue | dropped |
| 506 | `SLOW_LOOP` | warn | task | gap ms |
| 507 | `STACK_OVERFLOW` | fault | task | - |
| 508 | `OUT_OF_MEMORY` | fault | task | - |
| 511 | `FIRMWARE_ALARM` | fault | resets in a row | - |
| 601 | `AP_FAILED` | fault | - | - |
| 602 | `MDNS_FAILED` | warn | - | - |
| 603 | `DUMP_TIMEOUT` | warn | 1 console log / 2 portal log / 3 diag | - |
| 604 | `PIN_WRONG` | info | - | - |
| 605 | `HANDOFF_FAILED` | fault | 1 timeout / 2 not saved | - |
| 701 | `CAN_CHIP` | warn | status register | - |
| 702 | `IO_OUTPUT` | info | terminal | 1 on / 0 off |
| 703 | `IO_OVERLOAD` | warn | terminal | - |
| 704 | `IO_NO_LOAD` | info | terminal | - |
| 705 | `ADAPTERS_OFF` | warn | resets in a row | - |
| 901 | `BOOT` | info | reset cause | task |
| 902 | `LOG_CLEARED` | info | - | - |
| 903 | `CLOCK_SET` | info | new minus old s | - |
| 904 | `HEALTH` | info | lowest free heap bytes | lowest free stack bytes |
| 905 | `RESTART_PLANNED` | info | 1 bootloader | - |
| 906 | `FACTORY_RESET` | info | - | - |
| 907 | `FIRMWARE_ALARM_ACK` | info | - | - |
| 908 | `LEARNED_FORGOTTEN` | info | - | - |
| 909 | `DIAG_TABLE_FULL` | warn | code | - |

## Tests

`make test`: host tests of `logic/`, the page's JavaScript, the console against its simulated
device, and `test/consistency` for everything that exists twice. CI also compiles the firmware.

`make bench FAULTS=1` runs the test build (`make faults`, serial command `fault`). Hardware checks:
[`test-plan.md`](test-plan.md).

## Extending

| New | Goes into |
|---|---|
| rule | `logic/` with a test, wired into its task |
| battery setting | `SETTING_SPECS` (`Settings.h`), console `SETTINGS_KEYS` |
| charger | `CHARGE_SOURCES` (`logic/ChargeSource.h`), `parking.source` in `js/texts.js`, page-dev |
| notice | `NOTICES` (`logic/Notices.h`), `NOTICES` (`js/notices.js`), text in `js/texts.js`, page-dev |
| portal button | `ACTIONS` (`portal/Api.cpp`), text in `js/texts.js` |
| serial command | `SERIAL_COMMANDS`, `COMMANDS`, console `HELP`, demo device, Serviceanleitung |
| log category | `EventCategory.h`, `EventLog::categoryName`, page `cat`, page-dev, Serviceanleitung |
| diagnostic code | `DiagCode`, `DIAG_CODES`, table above |
| task | `Beat` and its tables (`logic/Watchdog`), a log category, `System::init`, tables above |
| device on a connector | [adapter](#adapters) |

## Limits

- Capping only affects chargers behind the charge output.
- Ageing of the battery is not tracked.
- After a power cut the counter is an estimate until the next full charge.
- A power cut while `meta.bin` is written restarts the log's numbering.
- Not verified on the device: counter after a watchdog reset, idle current.
