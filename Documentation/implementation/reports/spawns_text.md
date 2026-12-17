# Shared spawns and unreadable messages (2026-12-17, version 0.1.3)

## Spawns

The player saw every COMM2 match start with two bots on their own spawn: killed at once, the bots then shooting at no distance. The logs agree: the same first spawns in 8 of 8 matches, Emi and Goro on one start point, Emi with a frag before a shot.

Causes: the game draws any start point, taken or not, and its random numbers are the same each match ([interface](../../engine/interface.md)). Ours were too when a client hosts: seeded on another thread than the server's.

Now free start points only ([contract](../../contracts/bot_contracts.md)). COMM2 has 5 for this game type, IKARI 3, NIGHT 8.

| Run of the final build | Spawns | None free | Closest other player |
|---|---|---|---|
| Hosted, IKARI and COMM2 in rotation, 6 bots, 3 map starts, 95 s | 49 | 0 | 303 |

## Messages

"X joined the game", "X killed Y": Arial, 12 pixels high, through GDI (`CreateFontA` in `Client.exe`). Windows smooths the letters and the game turns each smoothed pixel solid, which fills them in. shogobot now asks for the font without smoothing; checked on screenshots at 1440x900. The size is unchanged.

Only a client started through shogobot gets this.
