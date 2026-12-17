# Licensing

shogobot's own code and documentation are MIT ([LICENSE](LICENSE)), the reverse-engineered engine descriptions included.

## Not in this repository

- **Shogo: Mobile Armor Division** (Monolith, 1998; LithTech 1) is a commercial game; you must own it. None of its files are distributed here. `tools/vendor.py` copies files from your own install into the gitignored `vendor/` for local analysis.
- **Monolith's Shogo source release** (v2.2, 1999) is not used: nothing here is copied or derived from it. [ShogoFRESH](https://github.com/KyodanCFG/ShogoFRESH), which is built from it, states that its licence forbids redistributing the source.
- **The Blood 2 SDK headers** (Monolith) are a reference for names and shapes only; nothing is copied from them.

## Ported code

- **OpenBlood2** (<https://github.com/demonixis/OpenBlood2>, copyright 2026 Yannick Comte and OpenBlood2 contributors, Apache License 2.0: [licence](licenses/OpenBlood2-LICENSE.txt), [notice](licenses/OpenBlood2-NOTICE.txt)): `src/nav/` (`collision`, `navigation`, `sha256`, `body_placement.h`, the `world.h` subset) is ported from its `src/engine/`; each file says so in its first line. The skill table and angle helpers of `src/dll/brain.cpp` follow its `src/server/bot_brain.cpp`.
- **kpcbot** (sister project by the same author, MIT): launcher, injection, hooks, log and the Python tools.

Third-party code added later is listed here with its licence. GPL code is not accepted.
