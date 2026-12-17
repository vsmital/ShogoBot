# Bots

## Decisions (2026-12-17)

- **On-foot maps only** (user's scope). The gate is the world's path, `Worlds\Multi\OF_*` (`sb_world_on_foot`); on any other world no bot is created.
- **A bot is a virtual engine client** ([clients.md](../engine/clients.md)): the engine's own `CreateClient` without a connection, so the game's enter, spawn, score and replication code runs unchanged. Proven by the spike up to entering the world.
- **Bots talk like clients**: every action is the message a real client sends, read by the game's own `OnMessage`. We never write object fields to fake game state.
- **Navigation is generated per map** from the world's `.DAT`, with OpenBlood2's generator; no shipped files.
- **Fair senses**: clear line of sight and what a player's HUD shows.
- **Deathmatch only**: the game has no other multiplayer mode ([gametypes.md](../engine/gametypes.md)); skill 1-5; settings as in kpcbot and OpenBlood2: built-in values, then the optional `%LOCALAPPDATA%\shogobot\shogobot.ini`, then the launcher's switches; no file in the program folder is read (`bots=`, `skill=3` or `skill=1,3,5` taken in turn, `1.reaction=1.5`; a bad line voids the file); the launcher's `--bots` and `--skill` win.
- **Both hosts**: the dedicated server and a game hosted from the game's own wizard run the same bot code.

## Decisions from M2 (2026-12-17)

- **Messages through ServerDE, not a fake engine reader**: the game reads messages only by ServerDE's virtual functions, so our copy of that table serves bot messages and the trace without knowing the engine's reader layout.
- **30 steps a second**: client-side physics against the world file's collision, one `0x64` each; the server carries the body on with the last velocity between messages, so a step starts from the last position **sent**, plus only what something else did to the body (`body_pos`: lifts, pushes, teleports).
- **Speed, gravity and body size come from the game** at run time. The jump links depend on `RunSpeed`, so the graph is made for the server's value and made again when the host changes it.
- **`IsCommandOn` is answered for bots** from what they do, as the engine keeps that state for connected clients only.
- **Bot count**: `shogobot-launch.exe --bots N`, 4 by default. **Bots enter each map after the people** (20 s at most), or their names are lost. On a mech map all bots leave; on the next on-foot map they are added again.

## Decisions from M3 (2026-12-17)

- **One physics** (`move_body` in `src/nav/shogonav.cpp`) moves the bots and checks jump links offline.
- **Graph**: built from the world file once, cached in `%LOCALAPPDATA%\shogobot\nav`; delete the folder to rebuild. Made by a thread at idle priority, as the game runs on one processor; at normal priority if it is not done in 20 s. Lift, ladder, hop and swim-out links are added at each map load.
- **Live obstacles**: doors that need a switch, solid props and whole breakable brushes close links while they are there. Bots now and then go and touch a closed door's switch.
- **One rider per small lift, one climber per ladder**: two players block each other.
- **Damaging liquid is never entered; a bot in other liquid leaves it after 12 s.**
- **Rescue teleport**: a bot wedged in the world for 1.5 s is moved to the nearest node (log: `WEDGED`). This is the one place where a bot does what a player cannot; a node that wedges twice is closed.

## Decisions from M4 (2026-12-17)

- **The client's rules are kept by the bot**, as the server checks none of them: time between shots, reload after a clip, time to change weapons, no mech weapons on foot.
- **Senses**: 160 degrees of view, or all around for 1.5 s after being hurt; a clear line from eye to eye against the world; a lost enemy is followed to where it was last seen.
- **Free start points**: the game draws any start point and kills whoever stands there. In a game with bots everybody, people too, gets a random one with no living player within 300 units, else the one farthest from all; a bot waits up to 15 s for a free one. Log: `spawn:`.
- **Spawn grace**: bots leave a player alone for 2 s after it spawns.
- **Aim**: limited turning speed plus an error renewed four times a second. A bot fires when its view has settled where it meant to aim, the error included.
- **Items**: a bot knows where the map's items lie. It learns that one is gone only by seeing the place or getting there, then expects it back after the respawn time.
- **Not used**: the Kato grenade (its blast is wider than its throw), the squeaky toy, the rifle's zoom, weapons dropped by the dead.

## Open questions

1. Can an on-foot map put a player in a mech, or is the mode fixed by the map? (decides whether the path gate is enough)
