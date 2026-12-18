# ShogoBot

Multiplayer bots for **Shogo: Mobile Armor Division** 2.2 (GOG). A launcher starts the unmodified game or its dedicated server and injects `shogobot.dll`, which adds bots that play deathmatch on the **on-foot** multiplayer maps (`OF_*`, all 12) by the game's own rules. Mech maps (`MCA_*`) get no bots. Nothing in the game folder is changed.

You need your own copy of the game. No game files are distributed here.

## Install

Unzip the release into any folder (or into the game folder). The launcher finds the game by, in order: `--game <folder>`, the `SHOGOBOT_GAME` environment variable, its own folder, the GOG install entry in the registry.

ShogoBot works only with the game build it was made for; it checks `object.lto` by SHA-256 and stays inert on any other build (see `%LOCALAPPDATA%\shogobot\shogobot.log`).

## Play with bots

**Host a game yourself:** start `shogobot-launch.exe`. The game's multiplayer wizard opens: choose *Host a new session*, click through to the list of levels, keep only `OF_*` levels and click *Finished*. The bots join once you are in. Friends join your game with the plain game; only the host needs ShogoBot.

**Dedicated server:** start `Dedicated server.bat` (or `shogobot-launch.exe --dedicated`) and set up the server in its wizard as usual.

Command-line switches, which win over the settings file:

- `--bots N`: bots to keep in a game (0..15); default 4.
- `--skill N` or a list such as `--skill 1,3,5`, taken in turn: their skill, 1 (weak) to 5 (strong); default 3.
- `--game <folder>`: where the game is.

Deathmatch is the only multiplayer mode Shogo has (the wizard's other game types are labels only). Bots run as fast as a player at whatever *Run speed* the host sets.

## Settings

Optional: `%LOCALAPPDATA%\shogobot\shogobot.ini` (copy `shogobot.ini.example` there and remove `.example`). It stays when you update ShogoBot; a file in the program folder is not read. One `key = value` per line; `#` starts a comment. If any line is not understood or a value is out of its range, the **whole file is ignored** and `shogobot.log` names the line. Restart the game after a change.

| Key | Values | Meaning |
|---|---|---|
| `bots` | 0..15 | bots kept in a game (`--bots` overrides) |
| `skill` | 1..5, or a list such as `1,3,5` | skill level of the bots, a list taken in turn (`--skill` overrides) |
| `<level>.<value>` | see below | changes one value of one skill level, e.g. `3.reaction = 0.8` |

### Skill levels

Each level 1..5 is a set of seven values. Angles are in radians (1 radian = 57 degrees).

| Value | Range | What it does | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|---|
| `reaction` | 0.05..5 s | time an enemy must be in sight before the first shot; starts again when the bot loses sight of it | 1.8 | 1.15 | 0.5 | 0.3 | 0.2 |
| `aim_error` | 0..0.6 rad | largest random aim offset, drawn anew 4 times a second; the bot shoots where it aims, so this is how much it misses by | 0.3 (17°) | 0.17 (10°) | 0.065 (4°) | 0.032 (2°) | 0.018 (1°) |
| `turn_rate` | 0.5..30 rad/s | how fast the bot can turn its view, in fights and while running around | 2 (115°/s) | 3.2 | 6 | 9 | 12 (690°/s) |
| `fire_cone` | 0..0.5 rad | how far the view may still be from where the bot means to aim when it fires, on top of the target's width | 0.015 | 0.025 | 0.035 | 0.05 | 0.06 |
| `vision` | 200..10000 units | farthest distance at which the bot notices an enemy (it also needs a clear line and the enemy within 160° of where it looks, unless just hurt or already fighting it) | 1200 | 1800 | 3000 | 4000 | 5000 |
| `awareness` | 0..1 | how much the bot wants items (health, armour, weapons, ammo); low values ignore all but the nearest and most needed | 0.15 | 0.3 | 0.65 | 0.85 | 1 |
| `agility` | 0..1 | how often the bot dodges in a fight (strafes, now and then jumps) | 0.1 | 0.3 | 0.65 | 0.85 | 1 |

Tips: `aim_error` decides how often bots hit (measured on OF_NIGHT, two bots a level, shots that hit at once: 31% at level 1, 29% at 2, 66% at 3 and 4, 78% at 5); a shorter `reaction` makes them shoot sooner; a larger `fire_cone` makes them fire more often while still turning, and miss more; `vision` mostly matters on large open levels. Too hard? Start with `skill = 1` or `2`.

Bots leave a player alone for 2 s after it spawns, and in a game with bots everybody spawns at a start point nobody is near. They do not use the Kato grenade, the squeaky toy, the rifle's zoom or weapons dropped by the dead.

Bots build a navigation graph per level the first time it is played (a few seconds); it is kept in `%LOCALAPPDATA%\shogobot\nav\`.

## Notes

- Bots are best on a LAN or for practice.
- Uninstall: delete the folder and `%LOCALAPPDATA%\shogobot` (your settings are there).
- Problems: `%LOCALAPPDATA%\shogobot\shogobot.log` (the last start) and `shogobot.old.log` (the one before).
- Weapons on the mouse wheel (the game's menu cannot bind it): with the game closed, add this line to `autoexec.cfg` in the game folder, next to its other `"##mouse"` lines. Swap `PrevWeapon` and `NextWeapon` to reverse the direction.
  ```
  rangebind "##mouse" "##z-axis" 0.010000 1000.000000 "PrevWeapon" -1000.000000 -0.010000 "NextWeapon"
  ```
- View lagging behind the mouse with dgVoodoo on a 60 Hz screen: set `FPSLimit = 59` in `dgVoodoo.conf` (measured: about 83 ms from mouse to picture without it, 17 ms with it). For smoother aiming also set `"inputrate" "1"` in `autoexec.cfg` (default 30). Change both with the game closed.
- The "joined the game" and "killed" messages are drawn without font smoothing, which the game turns into filled-in letters, but only for players who start the game through ShogoBot.
- Virus warnings: ShogoBot works by loading its DLL into the game as it starts, which some scanners distrust.

Documentation for developers: [Documentation/readme.md](Documentation/readme.md), [roadmap](Documentation/roadmap.md). Building: `tools\build.cmd` (Visual Studio 2022 Build Tools, x86, CMake and Ninja); `tools\package.ps1` also makes the zip. Licence: MIT ([LICENSE](LICENSE)), third-party parts in [NOTICE.md](NOTICE.md).
