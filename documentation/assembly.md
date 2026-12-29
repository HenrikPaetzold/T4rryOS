# Assembling hardware1

Parts: `make bom`. Solder joints: `make joints` writes a checklist. Values and functions:
[`hardware.md`](hardware.md#parts-of-hardware1).

## Reichelt names

| Name | Reference |
|---|---|
| `X7R-5 100N` (104) | C1, C7, C8 |
| `X7R-5 10N` (103) | C2, C3 |
| `Z5U-5 1,0µ` | C6 |
| `RAD FR 100/35` | C5 |
| `METALL 10,0` / `100` / `470` / `1,00K` / `4,70K` | R2 R3 / R4 / R10 R13 / R11 / R1 R12 |
| `1N 4148`, `SB 560`, `1,5KE 18A` | D1, D_REV1 D_IGN1, D_TVS1 |
| `PAN AQY212EH`, `BC 337-40`, `PB12N23P05Q` | U2, Q1, BZ1 |

`R9` (0 Ω) is a wire link.

## Polarity

- D1, D_REV1, D_IGN1, D_TVS1 stand: body on the round pad inside the printed circle, band up,
  top lead to the square pad (cathode).
- `D_5V1` the other way round: body on the square pad (cathode), band down, top lead to `A`.
  Fitted last, after the buck is set.
- C5: long leg to the square pad.
- Q1: flat side on the straight line of the silkscreen.
- U2: pin 1 on the square pad. BZ1: + on the square pad.

## Modules

- INA228: remove `R015` first, `VBUS` jumper open ([Modules](hardware.md#modules)).
- DS3231: insert the CR1220 before soldering.
- Trim the legs of screw terminals and cell holder flush.
- Mini360: set to 5.0 V at `TP1` with `D_5V1` left out.
- DS18B20: red +3V3, yellow data, black GND.

Field wires are 0.5 mm², twisted, not tinned.
