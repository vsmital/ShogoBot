# Server shell

`GetServerShellVersion` returns 3: the Blood 2 SDK's interface (`servershell_de.h`, 15 callbacks). The shell object holds the callback pointers from +4; the call sites in `server.dll` and `Client.exe` agree. Our hooks on `Update`, `PostStartWorld`, `OnClientEnterWorld` and `OnMessage` are confirmed by runs; the other entries are candidates.

| Offset | Callback | Handler (`object.lto` RVA) |
|---|---|---|
| +0x04 | `ServerAppMessageFn` | |
| +0x08 | `OnAddClient` | `0x4c2b0` |
| +0x0c | `OnRemoveClient` | `0x4c310` |
| +0x10 | `OnClientEnterWorld` | `0x4c340` (creates the player, ignores the client data) |
| +0x14 | `OnClientExitWorld` | `0x4c4d0` |
| +0x18 | `PreStartWorld` | `0x4c590` |
| +0x1c | `PostStartWorld` | `0x4c5a0` |
| +0x20 | `OnMessage` | `0x4c700` |
| +0x24 | `OnObjectMessage` | |
| +0x28 | `OnCommandOn` | `0x4ce60` |
| +0x2c | `OnCommandOff` | `0x4d4e0` |
| +0x30 | `Update` | `0x4df40` (64 calls/s on the dedicated server) |
| +0x34 | `OnPlaybackFinish` | |
| +0x38 | `CacheFiles` | |
| +0x3c | `SRand` | |

## Client messages

Confirmed entries were recorded from a real client (`SHOGOBOT_MSGTRACE`, 2026-12-17) or are sent by our bots with the expected effect. Handlers are `object.lto` RVAs. Types: b byte, w word, v vector (3 floats), r rotation (4 floats), s string.

| Id | Handler | Content | Status |
|---|---|---|---|
| `0x64` player update | `0x4cc80` (`0x40820`, `0x41010`) | w flags; 1: b yaw (signed, 127 = pi); 2: r view; 8: bit 0x10 = chase view; 0x20: b animation flag, no position follows; 0x40: v; then, without 0x20: b position stamp, v position, w w w velocity (signed), b on ground | confirmed for flags 1, 2; rest candidate |
| `0x71` | | b run lock | confirmed |
| `0x73` respawn | `0x3e8a0` | empty; only while the player state is 2 | confirmed |
| `0x74` multiplayer init | `0x3fb80`, then `0x3e8a0` | b mecha 1-4, b colour 1-8, s name; spawns the player | confirmed |
| `0x82` weapon change | `0x3f4c0` | b weapon slot | confirmed |
| `0x83` | `0x41420` | b weapon slot, b value stored in the weapon | candidate |
| `0x84` weapon sound | `0x41490` | b type, b weapon, v position, s file; passed on to the other clients | confirmed (client only) |
| `0x85` weapon fire | `0x411b0` | v origin, v direction, f unused, b spread seed, b weapon id (bit 7 = second mode) | confirmed |
| `0x9a`, `0xd2`, `0xd5`, `0xdc` | | | candidate |
| `0x6b` / `0x6c` | | chat / cheat | candidate |
| `0xb4`, `0xb5` | `0x4d540`, `0x4dad0` | load game, save game (single player) | candidate |

After entering, a client sends `0x74`, `0x71`, `0x82` (slot 13, the pistols), then `0x64` continuously (about 7 a second at its default update rate).

**Position.** The client is authoritative: the game moves the object with the engine's collision (`MoveObject`) and teleports it only if it ends more than the tolerance (player +0x3c0, 450) away. The message counts only if its stamp equals the player's (+0x404), which the game raises whenever it moves the player itself.

**Respawn.** A dead body keeps the last velocity its client sent; a falling bot that died hurt itself at the respawn until it sent a zero velocity when dead.

## ServerDE

The order of `server_de.h` (Blood 2 SDK) holds for every entry we use. Function pointers start at +4: `CreateString` 0x74, `GetStringData` 0x84, `GetClientUserData` 0xf0 (the `CPlayerObj`), `IsCommandOn` 0x144, `GetNextObject` 0x1b8, `GetObjectName` 0x1c0, `GetObjectPos` 0x1d0, `TeleportObject` 0x1e0, `GetObjectRotation` 0x1e8, `GetObjectFlags` 0x1f8, `GetContainerCode` 0x26c, `GetObjectContainers` 0x270 (four arguments: object, object list, **flags list**, size; three crash the server). Virtual functions: `ReadFromMessage*` from 0x40 (float, byte, word, dword, string, vector, compressed vector, compressed position, rotation, object, HSTRING), then +0x80 over the SDK's own list: `GetGlobalForce` 0x88, `MoveObject` 0xe4, `GetObjectDims` 0xf4, `SetVelocity` 0x104.

Bot messages are read through our copy of ServerDE's virtual table, in which the `ReadFromMessage*` slots recognise our own reader (`src/dll/message.cpp`).

## Start points (`object.lto`, 2026-12-17)

| Fact | Evidence |
|---|---|
| `0x3f0d0(this = player, from)`, called only at `0x3e998` in the spawn: lists `ShogoStartPoint` objects whose game type `+0x18` equals the player's `+0x438`; in types 1 and 2 a uniform random one (`0x49fa0`), taken or not | disassembly, run (hooked) |
| The player's `+0x438` is not the server's game type before its first spawn | run |
| `0x415a0(this = player, pos)`: goes through the living `Sanjuro` objects around the spawn, the telefrag | disassembly (partly read), runs |
| ServerDE `0xa4` list of objects by class name (first link, count; link = object, next), `0xb0` frees it, `0x140` object to game object | disassembly, run (called) |
| C runtime `rand` is not seeded on the server thread, so each match drew the same start points | runs: identical first spawns in 8 of 8 |
