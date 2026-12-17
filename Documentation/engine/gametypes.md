# Game types

Shogo 2.2 has one working multiplayer mode: deathmatch, everyone for themselves. There is no team mode, on foot or in mechs (2026-12-17).

The type is the first byte of the server shell's game info (`+0x3b0`), from `NetGameType` (client wizard) or `GameType` (server config):

| Type | Label in the client's session list | In the game |
|---|---|---|
| 0 | | Single player |
| 1 | Deathmatch | Works |
| 2 | Capture the Flag | Label only |
| 3 | Cooperative | Label only; a few single-player steps also run for 3 |

| Evidence | Where |
|---|---|
| The labels are used in one place, the session list; no module has another string about teams or capturing flags | `cshell.dll` `0x1f0a0` |
| The server code mostly asks "0 or not"; types 1, 2 and 3 differ only in which start points count and in single-player setup for 0 and 3 | `object.lto` `0x3f15c`, `0x3f18e`, `0x2fd8a`, `0x2d3a7`, `0x4cf8b` |
| A player's init message has a mech, a colour and a name, no team | `0x74`, [interface.md](interface.md) |
| All 22 multiplayer maps have start points of type 1 (some also one or two of type 0), none of type 2 or 3, and no object of a flag or base kind | world files |
| Servers set to type 2 and 3 on OF_NIGHT: every player spawns at (0 0 0), frags count as in deathmatch | runs `type2`, `type3`, 60 s each, 4 bots |
