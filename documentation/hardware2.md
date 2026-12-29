# hardware2

SMD board for factory assembly: 100 × 52 mm, four layers. `t4rryos.conf` decides what its terminals
`IO1`–`IO4` do. Checked against the data sheets; never ordered, never powered.

![hardware2](assets/hardware2.jpg)

```
        SWITCH POWER     IO 1-2  IO 3-4      ORION BYPASS SENSE
        ┌─────────────────────────────────────────────────────────────┐
    I2C ┤ supply, 5 V     outputs            charger contact          │ antenna
  SHUNT ┤ INA228     buzzer     inputs      VE.Direct      CAN        │ Pico 2 W
        │                                                  cell       │ USB
        └─────────────────────────────────────────────────────────────┘
        BUTTON PROBE     VE.DIRECT 1, 2      CAN           CR1220
```

Pins and references as on hardware1. No firmware yet for CAN, `VE.DIRECT 2` and the I²C connector.

## Terminals

Pluggable screw terminals, 3.5 mm, 0.14–1.5 mm², 8 A: Phoenix Contact MC 1,5/x-G-3,5 on the board,
MC 1,5/x-ST-3,5 on the cable. Whether a small plug fits a larger socket is not verified: check the
label. Poles from left to right, `SHUNT` from top to bottom.

| Socket | Plug | Label | Poles | Function |
|---|---|---|---|---|
| 5 poles, 1844249 | 1840395 | `SWITCH` | `OUT IN` | power switch |
| | | `POWER` | `IGN GND BAT` | ignition, battery |
| 8 poles, 1844278 | 1840421 | `IO 1-2` | `12V IO1 IO2 12V` | configurable |
| | | `IO 3-4` | `12V IO3 IO4 12V` | configurable |
| 6 poles, 1844252 | 1840405 | `ORION` | `H L` | isolated contact for the charger |
| | | `BYPASS` | `BYP BYP` | bypass switch, charger pole |
| | | `SENSE` | `GND SNS` | bypass switch, sense pole |
| 4 poles, 1844236 | 1840382 | `BUTTON` | `BTN GND` | button; `GND` also for the probe |
| | | `PROBE` | `DAT 3V3` | DS18B20 |
| 3 poles, 1844223 | 1840379 | `CAN` | `GND H L` | CAN |
| 2 poles, 1844210 | 1840366 | `SHUNT` | `S- S+` | sense leads |
| JST SH, 4 pins | | `I2C` | | sensors, Qwiic / STEMMA QT |
| JST PH, 4 pins | | `VE.DIRECT 1`, `2` | | Victron devices |

`CAN 120R` on: 120 Ω termination, for a board at the end of the bus.

## IO1–IO4

Each an output or an input:

| | |
|---|---|
| Output | switches to GND, 0.5 A each, 2 A together; off while the Pico boots |
| Protection | the NCV8402AD limits current, temperature and voltage (clamp 42–55 V); no flyback diode needed for a relay |
| Input `IO1`, `IO2` | analog, 0–36 V, ÷ 11 |
| Input `IO3`, `IO4` | digital, on above 8.1 V, off below 3.2 V *(calculated)* |
| Poles `12V` | behind the switch and `F1`: 0.5 A together at 20 °C, 0.37 A at 60 °C *(typical, not verified)*, resets itself |

- A contact, relay coil or small lamp goes between `IOx` and the `12V` next to it.
- Larger loads: through a relay, with their own fuse and ground at the fuse box.
- A sensor with three wires takes its ground from the busbar.
- A device fed from elsewhere needs its own fuse: the outputs only limit at 2.3–3.7 A.
- No reverse polarity protection.
- The input reads an output back: a load without supply and a short to 12 V show.
- `loads` is on in normal use. Use it on a control input: a relay coil held all day takes about
  2–3.5 Ah *(75–150 mA, not verified)*.

| Role in `[io]` | Direction | Use |
|---|---|---|
| `charge_engine` | out | charger that runs with the ignition |
| `charge_other` | out | solar or shore charger |
| `loads` | out | on while loads may run, for example a BatteryProtect *(wiring not verified)* |
| `alarm` | out | external horn or lamp |
| `voltage` | in | starter battery, `IO1` and `IO2` only |
| `contact` | in | 12 V or contact input |

Rules: [`documentation.md`](documentation.md#io1io4). Ignition and bypass have their own terminals.

A charger with a contact input belongs on `ORION`. An Orion on `IO1`–`IO4` needs a common ground and
switches on below 500 kΩ between `L` and `H` (Victron manual); the inputs load the terminal with
1.1–1.3 MΩ *(not verified at the charger)*.

## Pin map

| GPIO | Pin | Net | Use |
|---|---|---|---|
| 0–3 | 1, 2, 4, 5 | `CAN_MISO`, `CAN_CS`, `CAN_SCK`, `CAN_MOSI` | SPI0 to the MCP2515 |
| 4, 5 | 6, 7 | `SDA0`, `SCL0` | clock, `I2C` connector |
| 6, 7 | 9, 10 | `SDA1`, `SCL1` | INA228 |
| 8, 9 | 11, 12 | `VE1_TX`, `VE1_RX` | UART1, `VE.DIRECT 1` |
| 10 | 14 | `CAN_INT` | |
| 11 | 15 | `BYPASS_SENSE` | |
| 12, 13 | 16, 17 | `IO3_IN`, `IO4_IN` | digital |
| 14, 15 | 19, 20 | `IO1_OUT`, `IO2_OUT` | high = on |
| 16 | 21 | `ONEWIRE_DATA` | |
| 17 | 22 | `CHARGE_EN` | |
| 18 | 24 | `BTN` | |
| 19 | 25 | `BUZZER` | |
| 20, 21 | 26, 27 | `IO3_OUT`, `IO4_OUT` | high = on |
| 22 | 29 | `VE2_RX` | `VE.DIRECT 2`, UART over PIO |
| 26 | 31 | `IGN_SENSE` | |
| 27, 28 | 32, 34 | `IO1_IN`, `IO2_IN` | ADC1, ADC2 |

## Parts

| Part | Value / type | |
|---|---|---|
| `U1`, `L1`, `C9`–`C12` | AP63205WU | 5 V fixed, 32 V input, values from its data sheet |
| `D_REV1`, `D_IGN1` | M7 | reverse polarity |
| `D_TVS1` | SMBJ18A | clamps at 29.2 V |
| `C5`, `C16` | 2 × 10 µF ceramic | hot plug at 14.6 V peaks at about 25 V *(simulated)* |
| `U3`, `R2`, `R3`, `C1`–`C3` | INA228 | 0x40, next to its terminal |
| `U4`, `Y1`, `C18` | PCF8563T | 0x51; about 1 min per month off |
| `BT1`, `R21`, `D5`, `D2` | CR1220 | supplies the clock while the board is off: at most 0.65 µA, about 6 years *(calculated)* |
| `U2`, `R10` | AQY212EH | closes `L`–`H`, isolated, as on hardware1 |
| `U5`, `U6` | NCV8402AD | outputs of `IO1`–`IO4` |
| `U7`, `R23`–`R39` | SN74HCT125 | 5 V for the gates: at 3.3 V the thermal protection of the NCV8402AD is unreliable |
| `U8`, `U9`, `R25`–`R42` | MCP6002, 1 MΩ dividers | buffers: the RP2350 A2 needs a source below 8.2 kΩ (erratum E9) |
| `U10`, `Y2` | MCP2515, 16 MHz | about 5 mA from power-up, at most 5 µA once the firmware puts it to sleep |
| `U11`, `D3`, `R46`, `SW1` | TJA1042T/3, NUP2105L | bus pins ±58 V; standby until the MCP2515 releases it |
| `Q2`–`Q4`, `R47`–`R56`, `D4`, `C31` | AO3400A | VE.Direct levels: 3.3 and 5 V devices, the send level follows the device |
| `R57`, `R58` | 100 Ω | in series with the `I2C` connector |
| `R14`, `R15`, `C15` | 1 kΩ, 100 nF | long leads at bypass sense and button |
| `R20` | 4.7 kΩ | limits the current into GPIO26 |

After a cell change the clock output of the PCF8563 draws up to 1.1 µA until the next start.

`VE.DIRECT`: pin 1 GND, 2 RX, 3 TX, 4 open. Socket 1 reads and writes, socket 2 reads. Not isolated;
10 Ω in each GND lead.

The `I2C` connector and the probe share 100 mA of the Pico's 3.3 V.

No part under the Pico, where the bars of its pin headers run; no copper at the antenna. The design
rules check both.

## Assembly

JLCPCB fits everything but the Pico. The cell goes in from the board edge, plus up. Order the six
plugs separately.

Solder a Pico 2 WH straight into its two rows of holes, after steps 1–3 of the first power-up.
Antenna to the top edge. Cut the pins below the board.

Order files: `make bom BOARD=2`, `make gerbers BOARD=2`, `make jlc`. In the order:

- 4 layers, 1.6 mm, green, economic assembly, top side.
- Tick the rows JLCPCB leaves unselected.
- Compare the rotation of every IC, diode and connector in the preview with the pin 1 marks on the
  board *(angles not verified)*.

5 boards, 2 assembled (2026-12-29): 125–153 USD with DHL to Switzerland, plus VAT and about CHF 19
customs handling. The cart shows the exact loading fee. Each further assembled board about 23 USD.

## First power

Lab supply at 12 V, limit 100 mA. Steps 1–3 without the Pico.

| # | Check | Expected |
|---|---|---|
| 1 | `POWER` at 12 V, `SWITCH` open | below 1 mA *(estimated)* |
| 2 | `SWITCH` bridged | 5.0 V at `TP1`, below 20 mA *(estimated)* |
| 3 | 3.3 V on Pico pad 36, I²C scanned | `U3` at 0x40, `U4` at 0x51 |
| 4 | Pico soldered, `make upload` with `[board] version = 2`, then commissioning 1–21 of [`hardware.md`](hardware.md#commissioning) | as there |
| 5 | Cell in, clock set, supply and USB off for an hour | time still correct |
| 6 | Voltage across `R21` with the supply off | at most 0.65 mV (0.65 µA) |

## Tests of the new functions

*fw*: needs firmware that does not exist yet. Test build: `make faults`.

| # | Function | Check | Expected |
|---|---|---|---|
| 1 | IO outputs | power-up with a lamp between `12V` and each `IOx` | stays dark through the boot |
| 2 | IO outputs, test build | each output on (`fault io 15`), 0.5 A for 10 min | `IOx` below 0.2 V, `U5` and `U6` hand-warm |
| 3 | IO outputs, test build | output on, `IOx` shorted to `12V` | `F1` trips; works again after a minute |
| 4 | IO outputs, test build | relay switched 100 times | no reset, no I²C error |
| 5 | IO inputs | `IO1`, `IO2` raised to 15 V | within 3 % of the multimeter |
| 6 | IO inputs | `IO3`, `IO4` raised and lowered | on by 8.1 V, off by 3.2 V |
| 7 | Orion on `IOx` | 1 MΩ between `L` and GND, then 1 kΩ | off, then on |
| 8 | `ORION` | resistance `L`–`H`, charger remote off and on | open, then below 5 Ω |
| 9 | CAN, *fw* | second node at 500 kbit/s, `CAN 120R` on, second end terminated | frames both ways, no error counts |
| 10 | CAN, *fw* | power-up at a running bus | no error frame |
| 11 | VE.Direct | device plugged in, pins 2 and 3 on the scope | idle high at the device's level |
| 12 | VE.Direct | an MPPT (5 V), then a BMV (3.3 V) on `VE.DIRECT 1`, `vedirect1 = victron`; `VE.DIRECT 2` *fw* | `readings` shows their values |
| 13 | I²C, *fw* | sensor on a 50 cm cable | found; clock and sensor without errors for an hour |
| 14 | Shunt | current with all outputs switching | offset unchanged |
| 15 | WiFi | range beside a hardware1 board | the same |

## Enclosure

The draft in `hardware/hardware2/enclosure/` fits the former 52 × 51.6 mm board. Positions from the
top left corner of the board, in mm:

| | x | y |
|---|---|---|
| Board | 0–100 | 0–52 |
| M3 holes | 3.3, 75.5 | 16.4 |
| | 75.5 | 34.4 |
| | 19.2 | 48.7 |
| M2 holes under the Pico | 83.4, 94.8 | 2.7, 49.7 |
| Top edge: `SWITCH`, `POWER` | 0.3–19.3 | 0 |
| Top edge: `IO 1-2`, `IO 3-4` | 22.2–51.8 | 0 |
| Top edge: `ORION`, `BYPASS`, `SENSE` | 54.7–77.2 | 0 |
| Left edge: `I2C` | 0 | 21.2–27.2 |
| Left edge: `SHUNT` | 0 | 29.8–38.3 |
| Bottom edge: `BUTTON`, `PROBE` | 0.2–15.7 | 52 |
| Bottom edge: `VE.DIRECT 1`, `2` | 22.8–43.7 | 52 |
| Bottom edge: `CAN` | 45.6–57.6 | 52 |
| Bottom edge: cell | 61.6–75.0 | 52 |
| Bottom edge: USB of the Pico, on its headers | middle 89.1 | 52 |
| Buzzer, middle | 32.6 | 34.4 |

- The sockets end at the board edge: each plug goes through an opening in the wall.
- Room for ribs up to the lid: 2.9 mm between the sockets at the top edge, 1.9 mm between
  `VE.DIRECT 2` and `CAN`; a post through the hole between `PROBE` and `VE.DIRECT 1`.
- Strain relief for the cables at the wall.
- About 15 mm in front of the bottom edge to change the cell.
- No M3 hole at the bottom right: support it against the push of the USB plug.
- No metal at the antenna, top edge from 80 mm.
