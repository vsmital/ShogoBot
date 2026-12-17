# shogobot

Multiplayer bots for **Shogo: Mobile Armor Division** 2.2, for the **on-foot** multiplayer maps (`OF_*`). Mech maps (`MCA_*`) get no bots.

shogobot injects its own DLL into the stock game at launch; it changes no game files. You need your own copy of the game.

**State: early development.** Bots find their way around all 12 on-foot maps and play deathmatch at five skill levels: they aim, choose weapons and collect items. See the [roadmap](Documentation/roadmap.md).

## Playing

`shogobot-launch.exe --bots 4 --skill 3` opens the game's multiplayer wizard. Choose *Host a new session* and add `OF_*` maps; the bots join once you are in. A dedicated server: `shogobot-launch.exe --dedicated --bots 4`.

Settings: `%LOCALAPPDATA%\shogobot\shogobot.ini`, optional; start from [shogobot.ini.example](package/shogobot.ini.example). The launcher's `--bots` and `--skill` win over it.

## Building

`tools\build.cmd` (Visual Studio 2022 Build Tools, x86, CMake and Ninja); `tools\package.ps1` also makes the zip for players. Documentation: [Documentation/readme.md](Documentation/readme.md). Licence: MIT, see [NOTICE.md](NOTICE.md).
