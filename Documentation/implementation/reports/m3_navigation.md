# M3 navigation (2026-12-17)

Bots find their way around all 12 on-foot maps: doors, switches, lifts, ladders, jumps, water, breakable brushes. Dedicated server only.

## Offline

On every map each start point reaches the map's main area (`shogobot-nav.exe`).

## Roaming, final build (`run-roam`, 6 bots, 110 s a map, no fighting, one run each)

| Map | Goals | Links given up | Stuck 15 s | Deaths | Lift rides | Climbs | Rescues |
|---|---|---|---|---|---|---|---|
| COMM2 | 74 | 1 | 0 | 2 | 15 | 0 | 1 |
| IKARI | 150 | 1 | 0 | 5 | 0 | 0 | 0 |
| LOST_CAT | 76 | 0 | 0 | 1 | 0 | 0 | 0 |
| MADSKILLZ | 224 | 4 | 1 | 1 | 0 | 0 | 0 |
| MIDNIGHT | 195 | 1 | 0 | 2 | 0 | 0 | 0 |
| NIGHT | 130 | 2 | 0 | 2 | 0 | 0 | 17 |
| NIZCORPSES | 112 | 7 | 0 | 0 | 3 | 15 | 0 |
| QUAKER | 93 | 9 | 1 | 2 | 5 | 0 | 1 |
| RESEARCH | 42 | 0 | 0 | 4 | 32 | 2 | 0 |
| SEC1 | 208 | 0 | 0 | 2 | 0 | 0 | 5 |
| THERMAL | 129 | 1 | 0 | 1 | 0 | 17 | 1 |
| UNDERGROUND | 98 | 4 | 0 | 3 | 0 | 37 | 1 |

No crash. Every death came within 4.1 s of the first spawn, when bots spawn on top of each other; none later.

## Other checks

| Check | Result |
|---|---|
| Fight with map changes (`rotate-m3`: 8 bots, 420 s, 8 maps) | Pass: 17 map changes, 246 deaths, no crash |
| Real client on THERMAL with 5 bots (`see-m3`) | Pass: bots pass by, fight and score on its screen |
| Game folder | Unchanged |

## Open

- The roadmap's own check (5 minutes a map, no bot stuck over 10 s) was not run; MADSKILLZ and QUAKER each had one bot stuck for 15 s in 110 s.
- A shelf on NIGHT (z about 207) and a wall on SEC1 (z about 534) wedge bots; they are rescued by a teleport that a player would see.
- NIZCORPSES's lift and UNDERGROUND's ladder queue up with 6 bots.
- Breakable brushes: whether the way is free after one breaks is taken from the object being gone, not from a run that looked at it.
