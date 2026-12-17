# M2 puppet bot (2026-12-17)

Bots spawn with a name, walk circles with a client's physics, shoot whoever is in sight, die and respawn. Dedicated server only. They do not navigate and their aim is perfect: that is M3 and M4.

| Check | Result |
|---|---|
| Real client's messages recorded | Pass (`join`): ids and fields in [interface.md](../../engine/interface.md#client-messages). The fire message was read from the code, not recorded |
| Bots seen by a real client | Pass (`see`, `see4`): join lines, scoreboard with names, colours and frags; the model faces the right way, idles, and shows the selected weapon (slots 9 and 13) |
| Bot kills a human, a bot and itself; scored by the game | Pass (`see`: "You were killed by Akane"; a suicide costs a frag) |
| Human kills a bot | Not seen: nobody fired from the client |
| Map changes | Pass (`rotate3`): 8 bots, 420 s, 35 map changes, 10 maps, 231 score changes, no crash; THERMAL and MADSKILLZ in `rotate2` |
| Mech map in the rotation | Pass (`rotate`): all 8 bots left at the start of MCA_SPIRES |
| Game folder | Unchanged |

Fixed on the way: a respawned bot lost health to its old falling speed; bots could have used a freed player object just after a map change (guarded, never seen to crash).

Not checked: the running animation seen up close; weapons other than the pistols being fired.
