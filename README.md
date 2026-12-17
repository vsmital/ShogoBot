# shogobot

Multiplayer bots for **Shogo: Mobile Armor Division** 2.2, for the **on-foot** multiplayer maps (`OF_*`). Mech maps (`MCA_*`) get no bots.

shogobot injects its own DLL into the stock game at launch; it changes no game files. You need your own copy of the game.

**State: early development.** On a dedicated server, bots join, walk in circles, shoot and respawn (`shogobot-launch.exe --dedicated --bots 4`); they do not find their way around a map yet. See the [roadmap](Documentation/roadmap.md).

Build: `tools\build.cmd` (Visual Studio 2022 Build Tools, x86, CMake and Ninja). Documentation: [Documentation/readme.md](Documentation/readme.md). Licence: MIT, see [NOTICE.md](NOTICE.md).
