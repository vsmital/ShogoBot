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

**Names**: a person entering is told the names the players have at that moment, and a player gets its name only from its `0x74`, after entering. Whoever enters before a person and sends `0x74` later keeps the default name "Sanjuro" on that person's screen (observed on a hosted game).

**Removing a client that has flag 2** also clears flag 2 of the manager (+0x198); a hosted game then ends with "Disconnected from server" (observed).

## `Client.exe`

The built-in server is a separate compilation of the same code with the same records; the addresses are in [symbols.md](symbols.md). The host is a client with a connection and flag 2. When the host quits, the engine deletes the server shell.
