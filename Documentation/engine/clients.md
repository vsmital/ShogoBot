# Engine clients

The client record and its admission states are the same as in KISS Psycho Circus (kpcbot's `engine/clients.md`); offsets are in [symbols.md](symbols.md#structures).

## How a bot joins (confirmed on `server.dll`, 2026-12-17)

1. `CreateClient(manager, NULL, 0)`: the record is linked into the client list in state 1.
2. Set flag 0x100 (hello received) and flag 2 (local). Without the local flag the client stays in state 1, waiting for the file-list handshake.
3. The engine calls the shell's `OnClientEnterWorld`, which returns a player object; state becomes 2.
4. Set +0x2b4 to 3, the acknowledgement a real client sends once it has loaded the world; state becomes 3. Clear the local flag.
5. `RemoveClient(manager, client)` takes it out again; the server keeps running.

Then the bot sends what a client sends ([interface.md](interface.md#client-messages)): `0x74` with its name spawns it.

**World change**: the clients stay and re-enter. The old player objects are freed, and the client's state and user data may still be the old ones for a moment, so a bot sends nothing until `OnClientEnterWorld` has run for it in the new world.

## `Client.exe`

The built-in server is a separate compilation of the same code: `g_pServerMgr` is at `0x8c6a8`. `CreateClient` (about `0x434f0`) and `RemoveClient` (`0x440a0`) are candidates; our code creates bots in `server.dll` only.
