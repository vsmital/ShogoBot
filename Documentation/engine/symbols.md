# Symbols

Build shogo-43ccc209 ([binary.md](binary.md)). RVAs per module; add the load base at run time.

## Data

| Name | Module | RVA | Evidence | Status |
|---|---|---|---|---|
| `g_pServerDE` | `object.lto` | `0xd7750` | Argument stored by the setup exports | candidate |
| Server shell vtable | `object.lto` | `0x8b1f0` | Written by the shell constructor | candidate |
| `g_pServerMgr` | `server.dll` | `0x4e570` | Setter at `0x26d1a`; world name read through it in runs | confirmed |
| `g_pServerMgr` | `Client.exe` | `0x8c6a8` | Setter at `0x532b0`; world name read through it in runs | confirmed |

## Functions

| Name | Module | RVA | Evidence | Status |
|---|---|---|---|---|
| Server shell constructor | `object.lto` | `0x4bbd0` | Called by `CreateServerShell` on the new block | candidate |
| `CreateClient(mgr, conn, isLocal)` cdecl | `server.dll` | `0x1b8b3` | Called by us with a null connection, as the engine does at `0x1fc0b` | confirmed |
| `RemoveClient(mgr, client)` cdecl | `server.dll` | `0x1bfc2` | Called by us; client count back to 0 | confirmed |
| `CreateClient` | `Client.exe` | `0x434f0` | Same code as `0x1b8b3`; called by us in a hosted game | confirmed |
| `RemoveClient` | `Client.exe` | `0x440a0` | Same code as `0x1bfc2`; called by us, client count back to 1 | confirmed |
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
| Server manager | +0x190 / +0x198 / +0x19c | no-world flag / flags (2 = has a local client) / world | flag 2 confirmed, rest candidate |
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
| `CPlayerObj` | +0x8 | engine object | confirmed |
| | +0xa8 / +0xac / +0xb0 / +0xb4 | swim 175, run 500, walk 250, jump 550 (on foot) | run confirmed, rest candidate |
| | +0x130 / +0x13c | current weapon slot (-1 none) / weapons, 23 pointers | confirmed |
| | +0x1d8 / +0x1dc | maximum health / health | confirmed |
| | +0x1e0 / +0x1e4 | maximum armour / armour | candidate |
| | +0x370 | speed scale (the server's `RunSpeed`, 1.3) | confirmed |
| | +0x3c0 | position tolerance, 450 | confirmed |
| | +0x404 | position stamp (byte) | confirmed |
| | +0x418 | state: 1 alive, 2 dead | confirmed |
| | +0x420 / +0x430 | view rotation / chase view | candidate |
| | +0x4f8 / +0x508 | client / name (32) | candidate |
| | +0x52c | frags | confirmed |
| Weapon | +0x6c / +0x90 | owned (byte) / weapon id | confirmed |
| | +0x70 / +0x74 | ammo, with the clip / rounds in the clip | confirmed |

On-foot body: half size 22 x 45.1 x 22 (`GetObjectDims`; a new object has none before its first update), eye about 31.7 above the position, gravity 2000. Spawned weapon slots: 0, 9-13, 22; 13 = pistols (Colt 45), 14 = shotgun, 22 = tanto, 9-12 = mech melee ([weapons.md](weapons.md)).
