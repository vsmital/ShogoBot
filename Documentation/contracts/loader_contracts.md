# Loader

## Decisions (2026-12-17)

- **Inject a DLL; patch nothing on disk.** As kpcbot: `shogobot-launch.exe` starts the game suspended, loads `shogobot.dll` in a remote thread, resumes. Replacing `object.lto` through a mod REZ was rejected: it needs a full rebuild of the game module from Monolith's source (see [NOTICE.md](../../NOTICE.md)).
- **Import-table hooks and table swaps only**, no code patching. `ShogoSrv.exe`: `LoadLibraryA` catches `server.dll`, whose `GetProcAddress` is then hooked. `Client.exe` has the server built in: its own `GetProcAddress`. `Shogo.exe`: `CreateProcessA`, to follow into `Client.exe`.
- **Refuse unknown builds** by SHA-256 of `object.lto` (shell) and of the server code (`server.dll`, `Client.exe`); anything else is logged and left alone.
- **Bind fix**: the engine's bind to `255.255.255.255` (empty `BindIP`) becomes `INADDR_ANY`, as in kpcbot. Not shown to be needed for Shogo yet.
- **Static CRT, C++20, MSVC x86**, CMake with Ninja.
- **`Client.exe` is started directly** at the multiplayer wizard, with `Shogo.exe`'s command line (2026-12-17): `Shogo.exe` needs administrator rights, which we do not ask for. `--launcher` still goes through it.
- **Package** (2026-12-17): a zip with the launcher, the DLL, `shogobot.ini.example`, a batch file for the dedicated server, a player's `README.txt` and the licences; no installer. It is unpacked anywhere or into the game folder. The version is the one in `CMakeLists.txt`.
- **Log**: the launcher renames the last log to `shogobot.old.log` at each start.

## Open questions

1. Should other builds (retail 2.2, ShogoFRESH's modules) be supported?
