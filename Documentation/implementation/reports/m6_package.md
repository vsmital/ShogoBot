# Package (2026-12-17)

`tools\package.ps1` writes `out\release\shogobot-0.1.0.zip`. Tested from the unpacked zip, in a folder outside the repository with a space and accents in its name, with the game copy in `out\game`:

| Check | Result |
|---|---|
| Host a game through the wizard | Pass: bots join and fight, clean exit |
| Edited `shogobot.ini` (6 bots) | Pass: read from the package's folder, 6 bots |
| Bad line in `shogobot.ini` | Pass: file ignored, reported in the log with its line |
| `Dedicated server.bat`, no arguments | Finds the installed game by GOG's registry entry and starts `ShogoSrv.exe` with our DLL; its wizard was not clicked through |
| Wrong game folder | Pass: message, and the window waits when double-clicked |
| Local paths of the build machine in the files | None |
| Game folder | Unchanged |

Fixed on the way: log lines and launcher messages with an accented path were lost.

## Open

- Not tried on another computer, another Windows version, or a game folder with accents.
- The programs are not signed; virus scanners may object.
- Not published anywhere.
