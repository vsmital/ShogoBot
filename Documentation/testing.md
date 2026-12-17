# Testing

Runtime tests run the real game through `build\shogobot-launch.exe`, usually by the `game-runner` agent.

## Safety

- LAN or loopback only. The server config keeps `UseGameSpy`, `ServerReg` and `WebRegUpdate` at 0.
- Nothing is written into the game folder; configs go under `out/runs/`.
- Close the game by process id after each run.

## Scripts

- `powershell -File tools\run-dedicated.ps1 -Name <scenario> -Map OF_NIGHT -Seconds 25`: writes a config, starts `ShogoSrv.exe` through the launcher without its wizard, stops it by pid, copies our log to `out/runs/`. `-RunSpeed 1.0` for the host menu's speed (default 1.3); `run-roam.ps1` has it too.
- `-Map A,B,C -EndFrags 3 -Bots 8` on the same script rotates maps.
- `powershell -File tools\run-pair.ps1 -Name <scenario> -Bots 4 -Seconds 40 [-Shots 5]`: the same server plus a real client joining on loopback, with screenshots in `out/`. The client writes its config, so it runs from a copy of the game in `out\game` (copy the folder there once; set `FullScreenMode = false` in its `dgVoodoo.conf`).
- `powershell -File tools\run-host.ps1 -Name <scenario> -Map OF_NIGHT -Seconds 60 [-Bots 4] [-Shots 3] [-EndMinutes 1]`: a game hosted by a real client with bots; the script presses the wizard's buttons. Runs from `out\game`; screenshots and log go to the run's folder.
- `powershell -File tools\run-roam.ps1 -Seconds 110 -Bots 6 -Maps NIGHT,SEC1`: bots only walk; one line per map with goals, links given up, stuck, deaths, rides, climbs, rescues. Run it from a PowerShell prompt or with `-Command`, as `-File` does not split the list.
- `powershell -File tools\package.ps1`: builds and writes `out\release\shogobot-<version>.zip` from `package/`, `licenses/` and the build.
- `build\shogobot-nav.exe "<game folder>" worlds/multi/OF_NIGHT.dat [step]`: builds a world's graph offline and lists doors, lifts, ladders, and what each start point reaches.

## Test switches (environment variables)

| Variable | Effect |
|---|---|
| `SHOGOBOT_BOTS` | Number of bots (set by the launcher's `--bots N`) |
| `SHOGOBOT_SKILL` | Skill 1 to 5, or a list taken in turn: `1,5` (launcher: `--skill`; `run-dedicated.ps1 -Skill`) |
| `SHOGOBOT_NOFIGHT` | Bots do not see players: they only walk and collect |
| `SHOGOBOT_TESTSPOT` | The first bot stays in front of the first human, facing it, and changes its weapon every 5 s |
| `SHOGOBOT_MSGTRACE` | Log every client message and the values the game reads from it |
| `SHOGOBOT_DUMP` | Log a joining client's data block and engine record (hex), movers and solid props |
| `SHOGOBOT_MOVETRACE` | Log each step of a bot on a ladder or without progress |
| `SHOGOBOT_FRAMES` | `Client.exe`: every 5 s the frame rate, frame times and the bots' cost (`frames:` lines) |
| `SHOGOBOT_PORT` | Server port instead of 27888, for a test server beside a running one |
| `SHOGOBOT_NETTRACE` | Log the engine's Winsock calls |
| `SHOGOBOT_NOSHELL` | Do not hook `server.dll` |
| `SHOGOBOT_GAME`, `SHOGOBOT_DLL` | Launcher: game folder and DLL path |
