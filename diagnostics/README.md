# Diagnostics console

Terminal console over USB: live data, settings, chimes, fault log and firmware updates.

```
./diagnostics/t4rry-diag            # macOS, Linux
diagnostics\t4rry-diag.cmd          # Windows
./diagnostics/t4rry-diag --demo     # simulated device
./diagnostics/t4rry-diag --doctor   # missing tools and how to install them
```

Needs Python 3.9+ or `uv`; the first start sets up `diagnostics/.venv`.

| Folder | Content |
|---|---|
| `t4diag/` | the console (Python, Textual) |
| `firmware/` | `.uf2` files to flash without building |
| `exports/` | CSV exports and test reports, git-ignored |

Manual (German): [Serviceanleitung](../documentation/Handbuch.pdf). Protocol:
[`documentation.md`](../documentation/documentation.md#serial-protocol-t41).
