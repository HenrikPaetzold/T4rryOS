# Hardware

| Folder | Board | Status |
|---|---|---|
| `hardware1/` | through-hole parts and plug-in modules | current, being commissioned |
| `hardware2/` | SMD, assembled at the factory | in progress, never ordered |

Each has `pcb/` (KiCad) and `enclosure/` (print files). `make pcb`, `make gerbers` and `make jlc`
write to `pcb/fab/`; `BOARD=2` selects hardware2. Design:
[`hardware.md`](../documentation/hardware.md), [`hardware2.md`](../documentation/hardware2.md).
Licence: [CERN-OHL-P-2.0](LICENSE).
