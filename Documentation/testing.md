# Testing

Runtime tests run the real game through `build\shogobot-launch.exe`, usually by the `game-runner` agent.

## Safety

- LAN or loopback only. The server config keeps `UseGameSpy`, `ServerReg` and `WebRegUpdate` at 0.
- Nothing is written into the game folder; configs go under `out/runs/`.
- Close the game by process id after each run.

## Scripts

- `powershell -File tools\run-dedicated.ps1 -Name <scenario> -Map OF_NIGHT -Seconds 25`: writes a config, starts `ShogoSrv.exe` through the launcher without its wizard, stops it by pid, copies our log to `out/runs/`.
- `-Map A,B,C -EndFrags 3 -Bots 8` on the same script rotates maps.
- `powershell -File tools\run-pair.ps1 -Name <scenario> -Bots 4 -Seconds 40 [-Shots 5]`: the same server plus a real client joining on loopback, with screenshots in `out/`. The client writes its config, so it runs from a copy of the game in `out\game` (copy the folder there once; set `FullScreenMode = false` in its `dgVoodoo.conf`).
- `build\shogobot-nav.exe "<game folder>" <world>`: builds a world's navigation graph offline (nodes, components, start points on the graph, object classes).

## Test switches (environment variables)

| Variable | Effect |
|---|---|
| `SHOGOBOT_BOTS` | Number of bots (set by the launcher's `--bots N`) |
| `SHOGOBOT_NOFIGHT` | Bots do not shoot |
| `SHOGOBOT_TESTSPOT` | The first bot stays in front of the first human, facing it, and changes its weapon every 5 s |
| `SHOGOBOT_MSGTRACE` | Log every client message and the values the game reads from it |
| `SHOGOBOT_DUMP` | Log a joining client's data block and engine record (hex) |
| `SHOGOBOT_NETTRACE` | Log the engine's Winsock calls |
| `SHOGOBOT_NOSHELL` | Do not hook `server.dll` |
| `SHOGOBOT_GAME`, `SHOGOBOT_DLL` | Launcher: game folder and DLL path |
