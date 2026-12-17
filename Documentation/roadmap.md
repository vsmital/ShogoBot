# Roadmap

On-foot multiplayer maps only. Only the user accepts a milestone. A lot is done when its check has run, not when it compiles.

| Milestone | Scope | State |
|---|---|---|
| M0 | Reconnaissance, repository, tools, docs | Done, awaiting acceptance ([report](implementation/reports/m0_m1_start.md)) |
| M1 | Loader: launcher, injection, build check, shell hook, log | Dedicated server and in-game host done; unknown-build refusal not run ([report](implementation/reports/m0_m1_start.md)) |
| M2 | Puppet bot: a real player driven by our code, seen by other clients | Done, awaiting acceptance ([report](implementation/reports/m2_puppet.md)); a human fragging a bot not seen yet |
| M3 | Navigation on the 12 maps | Bots roam all 12 maps; the 5-minute check with no bot stuck is not run ([report](implementation/reports/m3_navigation.md)) |
| M4 | Deathmatch brain: sight, aim, fire, weapons, items, respawn, skill | Done, awaiting acceptance ([report](implementation/reports/m4_brain.md)); no match against a human yet |
| M5 | Team modes, if the game has any on foot | It has none ([evidence](engine/gametypes.md)); nothing to build |
| M6 | In-game host, options, packaging, release | In-game host ([report](implementation/reports/m6_host.md)) and package ([report](implementation/reports/m6_package.md)) done, awaiting acceptance; release open |

## M1 loader, remaining

| Lot | Scope | Check |
|---|---|---|
| L1 | `--launcher`: follow `Shogo.exe` into `Client.exe` (needs administrator rights) | Bots in a game started from `Shogo.exe`'s window |
| L2 | Build refusal | A copy of `object.lto` with one byte changed stays unhooked |

## M2 puppet bot

| Lot | Scope | Check |
|---|---|---|
| P1 | Record a real client's messages after entering; message reader of ours | Ids and fields `confirmed` in `engine/symbols.md` |
| P2 | Bot sends the multiplayer init (candidate id `0x74`): name, spawn | Listed with its name on a joining client's scoreboard |
| P3 | Move, turn, fire, switch weapons from code | Bot walks a circle and fires; a joining client sees it |
| P4 | Die, respawn, score | Human and bot frag each other; both counted |

## M3 navigation, remaining

| Lot | Scope | Check |
|---|---|---|
| N3 | 5-minute runs | 4 bots, each map 5 minutes, no bot stuck over 10 s |

## M4 deathmatch brain, remaining

| Lot | Scope | Check |
|---|---|---|
| B1 | Skill levels against people | A human plays levels 1, 3 and 5; the table is adjusted to what they report |
| B2 | Splash weapons | TOW and grenades get more than 1 kill in 100 |
