# Worlds

`.DAT` version 56, as Blood 2; read by `src/nav/shogoworld.cpp` from a folder or the REZ files.

A brush's points are already world coordinates. The vector after them is the brush's centre, which is also its live object's position; the stored box is shifted by it. Checked against live objects on 4 maps.

## Multiplayer maps

- On foot (`OF_`), supported: COMM2, IKARI, LOST_CAT, MADSKILLZ, MIDNIGHT, NIGHT, NIZCORPSES, QUAKER, RESEARCH, SEC1, THERMAL, UNDERGROUND.
- Mech (`MCA_`), 10 maps, not supported.

## Movers on the on-foot maps

| Map | Door | DestructableDoor | RotatingDoor | Lift | Ladder | Liquid |
|---|---|---|---|---|---|---|
| COMM2 | 30 | 8 | 1 | 3 | 1 | corrosive |
| IKARI | 23 | 12 | | | 3 | water |
| LOST_CAT | 3 | | | | | water, corrosive |
| MADSKILLZ | 6 | 2 | | | | |
| MIDNIGHT | 2 | 6 | | | | |
| NIGHT | 4 | 8 | | | | |
| NIZCORPSES | 11 | 2 | | | 2 | |
| QUAKER | 2 | 3 | | 1 | | |
| RESEARCH | 53 | 16 | | 8 | 4 | |
| SEC1 | 12 | 50 | 11 | | | |
| THERMAL | 2 | 55 | | | 4 | |
| UNDERGROUND | 2 | 2 | | | 2 | dirty water |

Other classes: `GameStartPoint` (103 in all), weapon power-ups (Shotgun, AssaultRifle, MachineGun, EnergyGrenade, TOW, KatoGrenade, Pistols, SqueakyToy), `FirstAid_10/15/25/50`, `BodyArmor_50/100/200`, Ultra power-ups.
