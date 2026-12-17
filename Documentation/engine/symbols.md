# Symbols

Build shogo-43ccc209 ([binary.md](binary.md)). RVAs per module; add the load base at run time.

## Data

| Name | Module | RVA | Evidence | Status |
|---|---|---|---|---|
| `g_pServerDE` | `object.lto` | `0xd7750` | Argument stored by the setup exports | candidate |
| Server shell vtable | `object.lto` | `0x8b1f0` | Written by the shell constructor | candidate |
| `g_pServerMgr` | `server.dll` | `0x4e570` | Setter at `0x26d1a`; world name read through it in runs | confirmed |
| `g_pServerMgr` | `Client.exe` | `0x8c6a8` | Setter at `0x532b0` | candidate (in our table, never run) |

## Functions

| Name | Module | RVA | Evidence | Status |
|---|---|---|---|---|
| Server shell constructor | `object.lto` | `0x4bbd0` | Called by `CreateServerShell` on the new block | candidate |
| `CreateClient(mgr, conn, isLocal)` cdecl | `server.dll` | `0x1b8b3` | Called by us with a null connection, as the engine does at `0x1fc0b` | confirmed |
| `RemoveClient(mgr, client)` cdecl | `server.dll` | `0x1bfc2` | Called by us; client count back to 0 | confirmed |
| `PutClientInWorld` | `server.dll` | `0x1b266` | Calls the shell's enter callback | candidate |
| `SetClientState` | `server.dll` | `0x1c188` | Writes client +0x2b0 | candidate |
| `CanEnterWorld` | `server.dll` | `0x1c1df` | Tests flags and the file list | candidate |
| `ConnectClientToWorld` | `server.dll` | `0x1c251` | Call chain of the states | candidate |
| `SendToClient` | `server.dll` | `0x1de92` | Checks +0x2c0 before sending | candidate |
| `StartWorld` | `server.dll` | `0x275ae` | Strings, calls PreStart/PostStart | candidate |
| `NewConnectionNotify` | `server.dll` | `0x1d973` | Calls `CreateClient` | candidate |

The shell's callback handlers are in [interface.md](interface.md).

## Structures

| Structure | Offset | Field | Status |
|---|---|---|---|
| Server manager | +0x190 / +0x198 / +0x19c | no-world flag / flags / world | candidate |
| | +0x1a4 | world file record; path at `[[record]]+0x16` | confirmed |
| | +0x220 | network manager | candidate |
| | +0x2f4 | client count | confirmed |
| | +0x2f8 | client list head; node +4 next, +8 client | confirmed |
| | +0x358 | server shell | candidate |
| Client (0x2d8 bytes) | +0xc / +0x10 | client data and length | candidate |
| | +0x2a4 | player object | confirmed |
| | +0x2ac | client id | candidate |
| | +0x2b0 | state: 1 loading, 2 waits for the enter acknowledgement, 3 in the world | confirmed |
| | +0x2b4 | enter acknowledgement (3) | confirmed |
| | +0x2b8 | flags: 2 local, 0x100 hello received | confirmed |
| | +0x2bc / +0x2c0 | name / connection (null for a bot; every read is checked) | name candidate, connection confirmed |
| Game's server shell | +0x1b0 | clients, array of 0x80 | candidate |
| | +0x3b0 | multiplayer game info, 0 in single player | candidate |
