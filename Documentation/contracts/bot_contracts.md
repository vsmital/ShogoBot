# Bots

## Decisions (2026-12-17)

- **On-foot maps only** (user's scope). The gate is the world's path, `Worlds\Multi\OF_*` (`sb_world_on_foot`); on any other world no bot is created.
- **A bot is a virtual engine client** ([clients.md](../engine/clients.md)): the engine's own `CreateClient` without a connection, so the game's enter, spawn, score and replication code runs unchanged. Proven by the spike up to entering the world.
- **Bots talk like clients**: every action is the message a real client sends, read by the game's own `OnMessage`. We never write object fields to fake game state.
- **Navigation is generated per map** from the world's `.DAT`, with OpenBlood2's generator; no shipped files.
- **Fair senses**: clear line of sight and what a player's HUD shows.
- **Deathmatch first**; skill 1-5; settings in `%LOCALAPPDATA%\shogobot\shogobot.ini` (planned).
- **Dedicated server first**, then the in-game host.

## Decisions from M2 (2026-12-17)

- **Messages through ServerDE, not a fake engine reader**: the game reads messages only by ServerDE's virtual functions, so our copy of that table serves bot messages and the trace without knowing the engine's reader layout.
- **30 steps a second**: client-side physics against the world file's collision, one `0x64` each; where the server's position differs (doors, players), the server's is taken.
- **Speed, gravity and body size come from the game** at run time. Step height (23) is still kpcbot's.
- **`IsCommandOn` is answered for bots** from what they do, as the engine keeps that state for connected clients only.
- **Bot count**: `shogobot-launch.exe --bots N`. On a mech map all bots leave; on the next on-foot map they are added again.

## Open questions

1. Can an on-foot map put a player in a mech, or is the mode fixed by the map? (decides whether the path gate is enough)
2. Which team modes exist on foot in 2.2?
