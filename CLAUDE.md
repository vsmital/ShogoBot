# CLAUDE.md

Guidance for Claude Code working in this repository.

## What this project is

shogobot adds multiplayer bots to **Shogo: Mobile Armor Division** (Monolith, 1998; LithTech 1, version 2.2, GOG) by injecting our own DLL into the stock game: no game source, no patched files on disk. Everything known about the game comes from disassembly, the Blood 2 SDK headers as a reference, and recorded runtime observation. [Documentation/readme.md](Documentation/readme.md) indexes the rest.

**Scope: the on-foot multiplayer maps only** (`Worlds\Multi\OF_*`, 12 maps). Mech maps (`MCA_*`) are not supported, and bots must never join one.

Sister projects with the same working method: `D:\KissPsychoBot` (kpcbot, same engine family and architecture: **look there first**, most of its bot code ports with new offsets) and `D:\Blood2-src` (OpenBlood2; source of the navigation and brain maths).

## Approach (decided 2026-12-17)

- `shogobot-launch.exe` starts `Client.exe` (in-game host) or `ShogoSrv.exe` (dedicated) suspended and injects `shogobot.dll`.
- The hook point is the engine/game boundary: the engine loads `object.lto` and calls `ObjectDLLSetup` and `GetServerShellFunctions`; we wrap entries of the server shell's callback table ([interface](Documentation/engine/interface.md)).
- A bot is an engine client without a connection ([clients](Documentation/engine/clients.md)). Contracts: [loader](Documentation/contracts/loader_contracts.md), [bots](Documentation/contracts/bot_contracts.md). Plan: [roadmap](Documentation/roadmap.md).

## Layout

| Path | What |
|---|---|
| `tools/` | Analysis tools for 32-bit images (`vendor`, `peinfo`, `strings`, `xref`, `disasm`, `rtti`, `rez`, `ghidra`, `check-docs`, all `.py`; `pe.py` is the shared reader), `build.cmd`, `run-dedicated.ps1`, `run-pair.ps1`, `run-host.ps1`, `run-roam.ps1`, `package.ps1` |
| `vendor/` | Per-build snapshot (gitignored): `bin/`, `rez/`, `analysis/*.tsv`, `ghidra/` |
| `out/` | Run outputs (gitignored): `out/runs/<time>-<scenario>/` |
| `Documentation/` | `engine/` reverse-engineered facts, `contracts/` decisions, `implementation/reports/` dated results |
| `src/` | `launcher/`, `dll/`, `common/` (injection), `nav/` (navigation library), `navtool/` (`shogobot-nav.exe`, offline graphs) |
| `package/`, `licenses/` | Files for the players' zip |
| `.claude/agents/` | `re-analyst` (one engine question, with evidence), `game-runner` (one in-game scenario) |

## Commands

```sh
python tools/vendor.py                                  # snapshot the install into vendor/<build>/
B=vendor/$(cat vendor/current)
python tools/xref.py $B/bin/object.lto -s 'OnFoot'      # references to matching strings
python tools/disasm.py $B/bin/object.lto 0x4c340        # capstone, targets annotated
python tools/ghidra.py decompile object.lto 0x4c340 -o out/dec.c
python tools/ghidra.py script object.lto DecompileAt.py out/dec.c 0x4c340   # when decompile says "no function"
python tools/check-docs.py
```

```powershell
tools\build.cmd
powershell -File tools\run-dedicated.ps1 -Name smoke -Map OF_NIGHT -Seconds 25 -Bots 4
& tools\run-roam.ps1 -Seconds 110 -Maps NIGHT,SEC1        # walking only, one summary line per map
powershell -File tools\run-pair.ps1 -Name see -Bots 4 -Seconds 40 -Shots 5   # plus a real client, from out\game
powershell -File tools\run-host.ps1 -Name host -Seconds 60 -Shots 3            # a client hosting with bots, from out\game
```

MSVC 14.44 x86 with CMake and Ninja. Ghidra 10.2.2 is in `D:/Programs/`. Test switches: [testing.md](Documentation/testing.md).

## Rules

### Engine facts

- **Never guess the ABI.** Every offset, prototype and layout comes from disassembly or a recorded observation and goes into [symbols.md](Documentation/engine/symbols.md) with its evidence and status. Code uses only `confirmed` entries.
- The Blood 2 SDK (`D:\Downloads\Blood2_downloads\2ndcut\AppHeaders\`) and kpcbot's findings are hypotheses until Shogo's code agrees.
- Addresses are RVAs of one build ([binary.md](Documentation/engine/binary.md)), per module. The DLL refuses unknown SHA-256s.
- The game modules have no RTTI and no PDB; names come from strings, SDK shapes and call sites.
- Monolith's released Shogo source is not used (see [NOTICE.md](NOTICE.md)). Changing that is the user's decision.

### Running the game

- LAN or loopback only; GameSpy and web registration stay off.
- Never write into the game folder (`D:\games\Shogo - Mobile Armor Division`) without asking.
- Close the game after each run, by process id.
- Our log is `%LOCALAPPDATA%\shogobot\shogobot.log`; runs are copied to `out/runs/`.

### Repository

- Game files never enter git; they live in the gitignored `vendor/`.
- One maintained description per topic: facts in `engine/`, decisions in `contracts/`, plans in `roadmap.md` only, dated results in `implementation/reports/`.
- Keep comments and docs minimal.

## Working with subagents

The main session owns the plan, the contracts and every commit. `re-analyst` records `candidate` entries; the main session promotes them. `game-runner` never changes code. Never two agents editing the same doc at once.
