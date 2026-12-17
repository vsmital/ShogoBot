# Bots

## Decisions (2026-12-17)

- **On-foot maps only** (user's scope). The gate is the world's path, `Worlds\Multi\OF_*` (`sb_world_on_foot`); on any other world no bot is created.
- **A bot is a virtual engine client** ([clients.md](../engine/clients.md)): the engine's own `CreateClient` without a connection, so the game's enter, spawn, score and replication code runs unchanged. Proven by the spike up to entering the world.
- **Bots talk like clients**: every action is the message a real client sends, read by the game's own `OnMessage`. We never write object fields to fake game state.
- **Navigation is generated per map** from the world's `.DAT`, with OpenBlood2's generator; no shipped files.
- **Fair senses**: clear line of sight and what a player's HUD shows.
- **Deathmatch first**; skill 1-5; settings in `%LOCALAPPDATA%\shogobot\shogobot.ini` (planned).
- **Dedicated server first**, then the in-game host.

## Open questions

1. Can an on-foot map put a player in a mech, or is the mode fixed by the map? (decides whether the path gate is enough)
2. What does the game do with a bot that has entered but not sent its init message?
3. Which team modes exist on foot in 2.2?
