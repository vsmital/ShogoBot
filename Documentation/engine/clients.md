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

## Frames and updates in `Client.exe` (2026-12-17)

| Fact | Evidence |
|---|---|
| The process may use one processor only (mask 1 of f), so any thread of ours competes with the game | observed (`SHOGOBOT_FRAMES`) |
| `0xe6a0(frame ticks)`: the `MaxFPS` limiter, called once a frame from `0xea05`; 0 = no limit, else 10 to 200 | disassembly, run |
| `UpdateRate` (`0x8274c`, 2 to 60) goes to the server on joining (`0x1653`); the server sends that many position updates a second, or one a frame to the host's own client | run: 19.9 a second at 20, 58 at 60, 60 hosted |
| `0x58160` reads the server time that heads an update and spreads the move over 1/`UpdateRate` | disassembly |
| `inputrate` (console variable, read into `0x8b210`): the least time in ms a relative axis event is spread over while less than two frames of movement are pending; mouse function `0x2b380`, called through the pointer at `0x83414` | disassembly, run at 30 and 1 |
