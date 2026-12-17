# Server shell

`GetServerShellVersion` returns 3: the Blood 2 SDK's interface (`servershell_de.h`, 15 callbacks). The shell object holds the callback pointers from +4; the call sites in `server.dll` and `Client.exe` agree. Our hooks on `Update`, `PostStartWorld` and `OnClientEnterWorld` are confirmed by runs; the other entries are candidates.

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

## Client messages (all candidate, from `OnMessage`'s dispatch)

| Id | Handler | Guess |
|---|---|---|
| `0x64` | `0x4cc80` | player update |
| `0x6b` | | chat |
| `0x6c` | `0x4ccc0` | cheat |
| `0x73` | `0x3e8a0` when state is 2 | respawn |
| `0x74` | `0x3fb80`, then `0x3e8a0` | multiplayer init, then spawn |
| `0x82`, `0x83`, `0x84`, `0x85` | `0x3f4c0`, `0x41420`, `0x41490`, `0x411b0` | |
| `0x9a` | `0x27a00` | |
| `0xb4`, `0xb5` | `0x4d540`, `0x4dad0` | weapon fire |
| `0xd2` | `0x40fa0` | |
| `0x71`, `0xd5`, `0xdc` | | |
