<p align="center"><img alt="T4rry" src="documentation/logo/t4rry-petrol.svg" width="280"></p>

# T4rryOS

Open charge control and battery monitor for 12 V LiFePO4 batteries in campers and boats. Runs on a
Raspberry Pi Pico 2 W, with your phone as the display. Built for a VW T4, made to fit other vehicles.

| hardware2, in progress | hardware1, current |
|---|---|
| <img alt="hardware2" src="documentation/assets/hardware2.jpg"> | <img alt="hardware1" src="documentation/assets/hardware1.jpg"> |

## What it does

- Blocks charging below 5 °C and above 45 °C; alarm if current flows anyway.
- Counts the charge with a shunt and an INA228.
- Charges only as far as the next trip needs.
- Phone page over its own WiFi: charge, days left, trip, settings, fault log. No app, no cloud.
- USB console: live data, diagnostics, firmware updates.
- Watchdog, fault log, a buzzer pattern per fault.

<p>
  <img alt="Charge" src="documentation/assets/portal-status.png" width="49%">
  <img alt="Trip" src="documentation/assets/portal-trip.png" width="49%">
</p>

## Status

> **Beli is not a full version yet.** It is a prototype: this release has not run on the device,
> hardware1 has not run in a vehicle, hardware2 has never been built.

[Test results](documentation/test-results.md) · [open items](documentation/open-items.md)

| | |
|---|---|
| `hardware1` | through-hole board with plug-in modules, soldered by hand |
| [`hardware2`](documentation/hardware2.md) | SMD board for factory assembly: four configurable terminals, CAN, VE.Direct, I²C; no firmware yet for CAN, `VE.DIRECT 2` and I²C |

## Build your own

```
make doctor     # missing tools
make setup      # name, WiFi, battery capacity, shunt, ignition
make upload     # build and flash the Pico over USB
```

Without hardware: `make page-dev` (phone page) and `make diag-demo` (console).

1. Order the board and parts: `make gerbers`, `make bom`.
2. Solder: [assembly](documentation/assembly.md).
3. Wire and commission step by step: [hardware](documentation/hardware.md).

The page, the console and the [manual](documentation/Handbuch.pdf) are in German.

## Safety

T4rryOS does not replace the BMS or the fuses, and it does not disconnect the battery. LiFePO4
only. Fuse every cable at the battery: it can deliver hundreds of amperes. Use at your own risk.

## More

[Firmware](documentation/documentation.md) · [Test plan](documentation/test-plan.md) ·
[First installation](documentation/t4.md)

Firmware and software: [MIT](LICENSE). Boards and enclosures: [CERN-OHL-P-2.0](hardware/LICENSE).
