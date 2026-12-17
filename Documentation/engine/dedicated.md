# Dedicated server

`ShogoSrv.exe` is a windowed MFC program. Options: `-config <cfg>`, `-go`, `-DLL`, `-emptyexit`.

`-go` skips the "Shogo Server Wizard" only when the config has all of:

| Key | Value |
|---|---|
| `DashGoInfo` | `1` |
| `ServiceName` | `Internet TCP/IP` (the exact driver name) |
| `NumLevels`, `Level0` … | at least one level, e.g. `Worlds\Multi\OF_NIGHT` |

The server listens on UDP 27888. `EndType 3` with `EndFrags` rotates the maps.

## Joining with a real client

`Client.exe -rez SHOGO.REZ -rez SOUND.REZ +multiplayer 1 +Connect 127.0.0.1:27888 +NetPlayerName <name> +HaveSettingInfo 1 +DontDisplaySettingsDialog 1` joins without any dialog (confirmed). [run-pair.ps1](../../tools/run-pair.ps1) does this.

[run-dedicated.ps1](../../tools/run-dedicated.ps1) writes a complete config. The shell's `Update` runs 64 times a second with an accurate frame time.
