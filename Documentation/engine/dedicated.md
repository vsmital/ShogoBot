# Dedicated server

`ShogoSrv.exe` is a windowed MFC program. Options: `-config <cfg>`, `-go`, `-DLL`, `-emptyexit`.

`-go` skips the "Shogo Server Wizard" only when the config has all of:

| Key | Value |
|---|---|
| `DashGoInfo` | `1` |
| `ServiceName` | `Internet TCP/IP` (the exact driver name) |
| `NumLevels`, `Level0` … | at least one level, e.g. `Worlds\Multi\OF_NIGHT` |

[run-dedicated.ps1](../../tools/run-dedicated.ps1) writes a complete config. The shell's `Update` runs 64 times a second with an accurate frame time.
