# Test results

Passed checks from `test-plan.md`; rows not listed are open. Firmware as in `info`; revisions before
Beli belong to the earlier private repository. Reports: `diagnostics/exports/` (not in git).

## L2 Pico alone

| ID | Date | Firmware | Result | Note |
|---|---|---|---|---|
| T2.1 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.2 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.3 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.5 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | 11 chime events; by ear in guide-board |
| T2.6 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.7 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.7a | 2026-12-08 | not noted | pass | by hand |
| T2.8 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.8a | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | log times in guide-board |
| T2.9 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.10 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.11 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.12 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.13 | 2026-12-08 | not noted | pass | by hand |
| T2.14 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.16 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | also commissioning 1 |
| T2.17 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T3.41 | 2026-12-08 | v0.1.0-alpha.1-32-g589b1fc | pass | |
| T2.7a | 2026-12-09 | v0.1.0-alpha.1-48-g8f2cd0c | pass | by hand |
| T3.17 | 2026-12-10 | v0.1.0-alpha.1-48-g8f2cd0c | pass | 9 h, 15 247 polls, no restart, freeHeap flat; brownout afterwards when the Mac woke (USB hub) |
| T3.18 | 2026-12-10 | v0.1.0-alpha.1-48-g8f2cd0c | pass | 2 of 15 247 `/api/status` unanswered: accepted, the page polls every 2 s |
| T2.4 | 2026-12-10 | v0.1.0-alpha.1-55-gf417c26 | pass | 894 polls in 60 min, freeHeap 350256 -> 348672 |
| T2.18 | 2026-12-10 | not noted | pass | newest entry the same after two restarts |

Every automatic row again on v0.1.0-alpha.1-44-g5fea5b7 (2026-12-09) and
v0.1.0-alpha.1-55-gf417c26 (2026-12-10, `make bench FAULTS=1 SOAK=60`).

## Test build on the Pico (`make bench FAULTS=1`)

Firmware v0.1.0-alpha.1-44-g5fea5b7, 2026-12-09.

| ID | Result | Note |
|---|---|---|
| T3.10 | pass | with a full log |
| T3.16 | part | 2048 entries without gaps, two dumps equal; 2026-12-10: 63 entries lost after the fault run, not reproduced |
| T3.22 | pass | |
| T3.23 | pass | |
| T3.24 | pass | |
| T3.25 | pass | `log` 8 s after a restart |
| T3.26 | pass | |
| T3.27 | part | entries held back without a clock; the second entry an hour later needs the DS3231 |
| T3.28 | pass | page export text in its button not yet seen |
| T3.29 | part | watchdog resets an hour apart need the DS3231 |
| T3.36 | pass | |
| T3.37 | pass | |
