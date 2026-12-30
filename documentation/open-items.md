# Open items

**Beli is not a full version yet.** Missing for one: the open checks on hardware1, the installation
in the vehicle, and a built and tested hardware2.

## hardware1

- Fit the INA228 and the DS3231, then commissioning 6, 10–12 and 17–21.
- Commissioning 3 and 4: idle current. 5: timeouts.
- Passed on a lab supply (2026-12-15): commissioning 1, 2, 7, 9, 13–16, bypass input, charger remote.
- `D_TVS1` has a bidirectional symbol; the part is unidirectional. The footprint is right.

## Firmware

- On the device: power-up with the probe fitted and a trip running gives only `· — ·`; bypass closed at room
  temperature gives `· · —` after 10–20 s.
- PCF8563, `IO1`–`IO4` and `VE.DIRECT 1`: not tested on hardware.
- Logo intro and home-screen icon on a phone.

## Installation

- Ignition fuse tap ([`t4.md`](t4.md)).
- Whether the Orion starts into a battery whose BMS has opened *(not verified)*.
- `CAPPING_ENABLED` stays off until commissioning 33.

## hardware2

- Not ordered. Before the order: rotation of every IC in JLCPCB's placement preview.
- Firmware for CAN, `VE.DIRECT 2` and the I²C connector.
- Enclosure for the 100 × 52 mm board ([`hardware2.md`](hardware2.md#enclosure)).
- Tests on the board: [`hardware2.md`](hardware2.md#tests-of-the-new-functions).
