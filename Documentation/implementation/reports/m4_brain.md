# M4 deathmatch brain (2026-12-17)

Bots see, aim, chase, dodge, choose weapons, reload and collect items, at five skill levels. Dedicated server only.

**The numbers below were taken with bots at twice a player's speed; see [speed_fix.md](speed_fix.md).**

## Skill

One bot of each level on NIGHT, 310 s (`m4skill`):

| Level | Frags | Shots | Shots that hurt at once |
|---|---|---|---|
| 1 | 2 | 52 | 11 |
| 2 | 3 | 93 | 24 |
| 3 | 23 | 299 | 191 |
| 4 | 34 | 327 | 220 |
| 5 | 62 | 466 | 351 |

Six bots of level 3 on NIGHT (`match3`, 310 s, before the last TOW and spawn fixes): 17 to 29 frags each, 36 to 46 items each. Levels 1 and 5 mixed on QUAKER (`match15`, same build): 1 to 4 frags against 47 to 67.

kpcbot and OpenBlood2 once measured the fire cone against the true target, so aim error delayed shots instead of causing misses. Shogo's bots measure it against the intended aim (`aim()` in `bots.cpp`). Checked with level 3's values for every bot and only `aim_error` by level, two bots a level, 200 s a map (`aim-*`), shots that hurt at once:

| Level | NIGHT | QUAKER |
|---|---|---|
| 1 | 26% of 496 | 20% of 627 |
| 2 | 35% of 480 | 25% of 643 |
| 3 | 58% of 428 | 58% of 522 |
| 4 | 68% of 423 | 70% of 504 |
| 5 | 77% of 440 | 73% of 484 |

## All maps, final build

8 bots of level 3, 10 frags a map (`m4fin1`, `m4fin2`, 540 s each): all 12 maps, no crash, **no bot stuck for 15 s**, no link given up, 8 rescues by teleport (COMM2 3, QUAKER 2, IKARI, NIGHT, RESEARCH 1 each).

Kills by the weapon then in hand: pistols 504, assault rifle 129, machine gun 77, shotgun 27, energy grenades 3, TOW 2.

| Check | Result |
|---|---|
| Wedge spots of M3 (`run-roam`, 110 s) | NIGHT 17 rescues before, 0 now; SEC1 5 before, 3 now, elsewhere on the map |
| Real client on NIGHT with 5 bots (`see-m4b`) | Pass: kill messages and scores on its screen |
| Settings file | Pass: read; a bad line is reported and the defaults stay |
| Game folder | Unchanged |

Fixed on the way: the graph took ground up to 60 degrees (Blood 2's limit) where Shogo's is 40; breakable brushes that share a name counted as whole until the last was gone; the TOW fired without its reload; a bot pushed into a wall as it spawned fell out of MADSKILLZ (seen once; its rescue has not been seen working).

## Open

- Nobody has played against these bots: whether level 3 suits an average player is not known, and the step from level 2 to 3 is large.
- The test client stood still and was not attacked in the screenshots looked at; a bot killing a human was last seen in M2.
- Splash weapons rarely kill: most fights are closer than their safe distance.
