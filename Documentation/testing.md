# Testing

Runtime tests run the real game through `build\shogobot-launch.exe`, usually by the `game-runner` agent.

## Safety

- LAN or loopback only. The server config keeps `UseGameSpy`, `ServerReg` and `WebRegUpdate` at 0.
- Nothing is written into the game folder; configs go under `out/runs/`.
- Close the game by process id after each run.

## Scripts

- `powershell -File tools\run-dedicated.ps1 -Name <scenario> -Map OF_NIGHT -Seconds 25`: writes a config, starts `ShogoSrv.exe` through the launcher without its wizard, stops it by pid, copies our log to `out/runs/`.
- `build\shogobot-nav.exe "<game folder>" <world>`: builds a world's navigation graph offline (nodes, components, start points on the graph, object classes).

## Test switches (environment variables)

| Variable | Effect |
|---|---|
| `SHOGOBOT_TESTBOT` | `1`: one bot client joins 2 s after an on-foot world starts (it neither spawns nor acts); `leave`: it also leaves after 12 s |
| `SHOGOBOT_DUMP` | Log a joining client's data block and engine record (hex) |
| `SHOGOBOT_NETTRACE` | Log the engine's Winsock calls |
| `SHOGOBOT_NOSHELL` | Do not hook `server.dll` |
| `SHOGOBOT_GAME`, `SHOGOBOT_DLL` | Launcher: game folder and DLL path |
