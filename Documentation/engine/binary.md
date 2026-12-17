# Build shogo-43ccc209

GOG 2.2. Linker 5.10 (MSVC 5); no RTTI or PDB in the game modules.

| Module | SHA-256 | Role |
|---|---|---|
| `object.lto` | `43ccc209c2a90758ed3163bc9a05e5efe6fa5171943cefe8eb6efcc0fb0558ce` | Server game code |
| `server.dll` | `e329a70272be94afea8771789be41f56a3295a785452e8f4611954f65353179f` | Server engine of `ShogoSrv.exe` |
| `Client.exe` | `91e04691dc604f23148ddc3c3ecd4b51d495cb0ee9a62e5ef1300a0ba11040e4` | Client engine, with the server built in |
| `cshell.dll` | `f79f4b4b091ae2d8fdd4e2fa5051444092ab64f038adc9324b57c1e6bb645f94` | Client game code |
| `ShogoSrv.exe` | `85e0ec9f0361f9106f029db3bf2667936785dc6b3f926dbdbffdb4fb08c9b674` | Dedicated server (MFC window) |
| `Shogo.exe` | `598d3dd11e93079fc5b6e5876f81c7aff1c3411aabcc2878404c2148664c3085` | Launcher |

`object.lto`, `cshell.dll`, `cres.dll` and `sres.dll` exist only inside `SHOGO.REZ`; the engine extracts `object.lto` to `%TEMP%` and loads it from there.

Launch chain: `start.exe` (GOG wrapper) → `Shogo.exe` → `CLIENT.EXE` by `CreateProcessA`, with the REZ list and `+multiplayer 0/1` on the command line. `ShogoSrv.exe` loads `server.dll` by `LoadLibraryA`. Install path in the registry: `HKLM\SOFTWARE\WOW6432Node\GOG.com\Games\1207658659`, value `path`.
