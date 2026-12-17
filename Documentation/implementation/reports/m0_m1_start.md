# M0, M1 and first checks of M2 and M3 (2026-12-17)

Build shogo-43ccc209. `tools\build.cmd` builds all targets with `/W4 /WX`.

| Check | Result |
|---|---|
| Dedicated server, OF_NIGHT, 25 s | Pass: `object.lto` accepted, 343 class definitions, shell hooked, world recognised as on foot, 321 updates per 5 s |
| Bot client joins (`SHOGOBOT_TESTBOT=leave`) | First run failed (stuck in state 1, no local flag); fixed, second run passed: player object returned, state 3, removed after 10 s, server kept running |
| Mech map MCA_SPIRES with `SHOGOBOT_TESTBOT=1` | Pass: no bot created |
| Game folder before and after all runs | Unchanged (names, sizes, times) |

Not run: injection through `Shogo.exe` into `Client.exe`, refusal of an unknown build, a real client looking at a bot.

## Offline navigation graphs

`shogobot-nav.exe` builds all 12 on-foot maps in 0.5-6.3 s. **Body size and speeds are kpcbot's, not Shogo's** (half width 20.5, half height 46.5, step 23, jump 380, gravity 1200, run 400), so these figures are provisional. Every start point is on the graph, except one on RESEARCH (6 of 7).

Start points inside the largest connected component, where not all are:

| Map | Start points |
|---|---|
| IKARI | 0 of 3 |
| MIDNIGHT | 0 of 9 |
| RESEARCH | 3 of 7 |
| UNDERGROUND | 3 of 7 |
| COMM2 | 5 of 6 |
| LOST_CAT | 8 of 9 |

Doors, lifts and ladders are not modelled yet, which may explain part of this (roadmap N2); MIDNIGHT has few of them, so its cause is open.
