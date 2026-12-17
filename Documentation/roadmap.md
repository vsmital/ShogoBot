# Roadmap

On-foot multiplayer maps only. Only the user accepts a milestone. A lot is done when its check has run, not when it compiles.

| Milestone | Scope | State |
|---|---|---|
| M0 | Reconnaissance, repository, tools, docs | Done, awaiting acceptance ([report](implementation/reports/m0_m1_start.md)) |
| M1 | Loader: launcher, injection, build check, shell hook, log | Dedicated server done; in-game host and unknown-build refusal not run ([report](implementation/reports/m0_m1_start.md)) |
| M2 | Puppet bot: a real player driven by our code, seen by other clients | Done, awaiting acceptance ([report](implementation/reports/m2_puppet.md)); a human fragging a bot not seen yet |
| M3 | Navigation on the 12 maps | Graph builds offline for all 12, with provisional body values |
| M4 | Deathmatch brain: sight, aim, fire, weapons, items, respawn, skill | Open |
| M5 | Team modes, if the game has any on foot | Open |
| M6 | In-game host, options, packaging, release | Open |

## M1 loader, remaining

| Lot | Scope | Check |
|---|---|---|
| L1 | In-game host: `Shogo.exe` → `Client.exe` injection | Shell hook lines in our log while hosting an `OF_*` map |
| L2 | Build refusal | A copy of `object.lto` with one byte changed stays unhooked |

## M2 puppet bot

| Lot | Scope | Check |
|---|---|---|
| P1 | Record a real client's messages after entering; message reader of ours | Ids and fields `confirmed` in `engine/symbols.md` |
| P2 | Bot sends the multiplayer init (candidate id `0x74`): name, spawn | Listed with its name on a joining client's scoreboard |
| P3 | Move, turn, fire, switch weapons from code | Bot walks a circle and fires; a joining client sees it |
| P4 | Die, respawn, score | Human and bot frag each other; both counted |

## M3 navigation

| Lot | Scope | Check |
|---|---|---|
| N1 | Build the graphs with Shogo's body, speeds and gravity (known, [symbols.md](engine/symbols.md)); find the step height | No kpcbot value left in `src/nav` users |
| N2 | Doors, lifts, ladders, destructible doors; water and corrosive fluid | All start points of each map in one component |
| N3 | Route following, unstuck, roaming; graph cache | 4 bots, each map 5 minutes, no bot stuck over 10 s |

## M4 deathmatch brain

Port kpcbot's `brain.cpp` and rebind it to Shogo's weapons and pickups. Check: a 5-minute match with frags on every bot, items taken, skill 1 and 5 measurably different.
