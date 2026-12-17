# shogobot

Multiplayer bots for **Shogo: Mobile Armor Division** 2.2, for the **on-foot** multiplayer maps (`OF_*`). Mech maps (`MCA_*`) get no bots.

shogobot injects its own DLL into the stock game at launch; it changes no game files. You need your own copy of the game.

**State: early development.** On a dedicated server, bots join, find their way around all 12 on-foot maps and play deathmatch at five skill levels (`shogobot-launch.exe --dedicated --bots 4 --skill 3`): they aim, choose weapons and collect items. Hosting from inside the game is not supported yet. See the [roadmap](Documentation/roadmap.md).

Build: `tools\build.cmd` (Visual Studio 2022 Build Tools, x86, CMake and Ninja). Documentation: [Documentation/readme.md](Documentation/readme.md). Licence: MIT, see [NOTICE.md](NOTICE.md).
