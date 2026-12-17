# In-game host (2026-12-17)

Bots play in a game hosted from Shogo's own multiplayer wizard. All runs used a copy of the game in `out\game`.

| Check | Result |
|---|---|
| Our launcher without switches, *Host a new session*, every page confirmed, 45 s of play, window closed | Pass: 4 bots by default, frags, clean exit |
| Bots fight the host and each other (`host1`) | Pass: the host (standing still) was killed; names and scores on its screen |
| Rotation NIGHT, QUAKER, MCA_ZERO, 1 minute each, 290 s (`hostrot`) | Pass: 4 map changes; no bots on the mech map, back on the next one; names right |
| Joining another server through our launcher (`joined`) | Pass: the client enters, our code stays idle |
| Dedicated server (`dedreg`, 80 s) | Pass: rotation, bots leave for the mech map |
| Game folder | Unchanged |

Fixed on the way: bots that entered a map before the host were all called "Sanjuro"; a mech map after an on-foot one ended the hosted game.

## Open

- Nobody has played a hosted game yet: how it feels, and frame rates with many bots, are not known.
- A second person joining a hosted game with bots was not tried.
- `--launcher` (through `Shogo.exe`) was not run: it needs administrator rights.
- A map name that does not exist in the rotation left the game at "Loading" (seen once, with bots; not compared with the stock game).
