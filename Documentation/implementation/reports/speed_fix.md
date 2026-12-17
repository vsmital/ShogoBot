# Bot speed (2026-12-17)

The first person to play found the bots extremely fast, perhaps choppy, and died right after each spawn (host menu, `RunSpeed` 1.0, COMM2, 4 bots, skill 3: about 8 deaths in 70 s).

## Causes

1. **Every step was made twice.** The server moves a body on with its last velocity between messages. Each bot step started from that position and added the whole step again.
2. **`RunSpeed` was fixed at 1.3** in the bots' physics.
3. Bots shot at players the moment they spawned.
4. Hidden by 1: our ground step slid a body down slopes while it stood.

All are fixed. Earlier reports of M2 to M6 were measured with 1 and 4.

| NIGHT, `RunSpeed` 1.0 | Ground speed | Mean jump of the body at a message |
|---|---|---|
| Real client | about 400 | |
| Bots before | 807 to 851 | 14.3 units, 30 times a second |
| Bots now | 352 to 364 | 1.8 units |

At 1.3: real client about 585, bots 461 to 495 on average, 556 to 622 in their fastest second (with jumps).

## Walking again (`run-roam`, 6 bots, 80 s a map, `RunSpeed` 1.0)

All 12 maps on the final build (55 to 80 s each): no bot stuck, except on COMM2 in one of two runs, where bots crowd at the small lift by (960 270 -1223); all got up in the end.

## Skill at the right speed

Two bots a level, NIGHT, 200 s, `RunSpeed` 1.0 (`fairskill`):

| Level | Frags | Shots | Shots that hurt at once |
|---|---|---|---|
| 1 | 5 | 94 | 31% |
| 2 | 10 | 260 | 29% |
| 3 | 45 | 453 | 66% |
| 4 | 46 | 472 | 66% |
| 5 | 62 | 545 | 78% |

A hosted game on COMM2 at 1.0 (`hostfix`, 75 s): the fastest second of each bot 382 to 405.

## Open

- How smooth the bots look on screen, and how hard they are, is for a person to judge.
- Crowding at COMM2's small lift.
