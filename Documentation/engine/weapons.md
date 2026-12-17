# Weapons, ammo and pickups on foot

Build `shogo-43ccc209`. Read from disassembly, world files and model files, so `candidate`, except what our bots' runs confirmed (2026-12-17): the owned, ammo (`+0x70`) and clip (`+0x74`) fields, one ammo per shot, the server refilling an empty clip at once, weapon changes by `0x82`, weapons 13 to 16, 18 and 19 killing players, and object flag 1 clearing when an item is taken. Addresses are `object.lto` unless marked `cshell`. "Derived" marks arithmetic, "guess" marks inference.

## Weapon ids

Slot and id are the same number. Names: table in `0x67840` (`cshell` `0x55290`). Objects (0xa0 bytes) are created by `0x6b210`.

| On foot | Mech only |
|---|---|
| 13 pistols (Colt45), 14 shotgun, 15 assault rifle, 16 energy grenade, 17 Kato grenade, 18 machine gun, 19 TOW, 21 squeaky toy, 22 tanto | 0 to 6 and 8 guns, 9 to 12 melee (9 = energy baton); 7 and 20 unused |

## Damage and ballistics

| Id | Base damage | Range | Spread n | Kind | Speed | Splash radius | Life s |
|---|---|---|---|---|---|---|---|
| 13 pistols | 20 | 3000 | 30 | hitscan | | | |
| 14 shotgun | 20 x 10 vectors | 2000 | 60 | hitscan | | | |
| 15 assault rifle | 25 (x 1.5 second mode) | 6000 | 5 | hitscan | | | |
| 16 energy grenade | 80 | | 10 | projectile, gravity | 2000 | 200 | 5 |
| 17 Kato grenade | 50 | | 10 | projectile, gravity, bounces | 750 | 300 | 3 |
| 18 machine gun | 30 | 2000 | 40 | hitscan | | | |
| 19 TOW | 120 | | 0 | projectile, straight | 2000 | 300 | 3 |
| 21 squeaky toy | 0 | 3000 | 0 | hitscan | | | |
| 22 tanto | 100 | 128 (reach) | 0 | melee trace | | | |

| Rule | Where |
|---|---|
| Damage = base x random 0.8..1.2 x weapon `+0x7c` (1.0), x `+0x98` in the second mode | `0x676b0`, constructor `0x4f940` (1.5 for id 15) |
| Range, splash, life, spread getters | `0x45d10`, `0x45e00`, `0x45ed0`, `0x67c90`; speed and kind in `0x43660` |
| Spread: a random integer in -n..n, x 0.001, along each of two axes (n = 30 is 0.03 rad at most per axis), seeded by the message's seed | `0x67c90`, `0x49fa0` |
| Ten vectors per shot for id 14, one otherwise | `0x66980` |
| TOW speed is also multiplied by the cvar `MissileSpeed` (1) | `0x43660` |
| Splash radius is scaled by the shooter's `+0x1c`: 0 gives 1.0, 1 gives 0.2. Players are constructed with 0; no write for players was found | `0x45e00`, `0x10650` |
| No hit-location multiplier for players | `0x44d50`, `0x45000` |
| Bullets and grenades (damage types 2, 8; also 7, 0xc) have a 5% chance of damage x 4, which also heals the attacker. Needs the byte at destructible `+0x5a`, 1 by default (`0x231e0`) | `0x24cb0`, `0x23b00`; constants `0x82d58`, `0x82d80` |
| Damage type (`+0x9c`): 13, 14, 15, 18 = 2; 16, 19 = 8; 17 = 0xb; 21 = 10; 22 = 1 | constructors `0x4f820`..`0x4fc80` |

**Explosions** (`0x446c0`, `0x2d7c0`, `0x2da90`): projectiles with a splash radius do no direct-hit damage. The `Explosion` object lasts 1.0 s; its radius grows from 25% to 100% in the first 0.5 s, then shrinks. At least every 0.1 s it deals base x (1 - t) to everything in the radius with a free line, without distance falloff. **The shooter is not excluded** (a self kill costs a frag, `0x23b00`). Derived: standing in it the whole time costs about 5.5 x base.

Energy grenades explode on contact (`0x43ee0`). Kato grenades bounce off the world (`0x4b1a0`) and explode on characters or after their life. TOW homing (`0x448f0`) needs a targeting upgrade.

**Alternate fire:** only the assault rifle on foot. Selecting slot 15 again toggles the zoom (`cshell` `0x57410`), which sets bit 7 of the weapon id in `0x85`.

## Shot timing and clips

Times are the first-person model animations (`MODELS\PV_WEAPONS\*_PV.ABC`, in ms); a shot leaves at each `FIRE_KEY`. Clip table: `0x66980`, `cshell` `0x53fe0`. Maximum: `0x6c1d0`.

| Id | Clip | Max ammo | Fire (shot at) | Reload | Select | Deselect |
|---|---|---|---|---|---|---|
| 13 | 22 | 200 | 140 (28) and 160 (53), alternating | 1966 | 800 | 400 |
| 14 | 1 | 100 | 1133 (0) | none | 1133 | 500 |
| 15 | 50 | 400 | 100 (100); zoomed 800 with 3 shots (0, 125, 250) | 800 | 500 | 400 |
| 16 | 6 | 50 | 1100 (0) | none | 600 | 299 |
| 17 | 1 | 50 | 1100 (0) | none | 600 | 299 |
| 18 | 30 | 400 | 90 (90) | 800 | 900 | 400 |
| 19 | 1 | 25 | 400 (225) | 2025 | 1500 | 500 |
| 21 | none | 10000, infinite | 966 (0) | none | 633 | 400 |
| 22 | none | 10000 | 600 (400) | none | 299 | 466 |

Client state machine: `cshell` `0x55f80`, `0x56040`, `0x55be0`. The reload starts when the clip reaches 0, only if the model has a Reload animation.

## Ammo

| Weapon object | Type | Meaning |
|---|---|---|
| `+0x11` | byte | second fire mode |
| `+0x5c` | int | state; message `0x83` only stores it |
| `+0x6c` | byte | owned |
| `+0x70` | int | **ammo, per weapon**; includes the rounds in the clip |
| `+0x74` | int | rounds left in the clip |
| `+0x78` | byte | infinite ammo (21) |
| `+0x90` | int | id |

A shot costs 1, the shotgun included; the tanto also counts down its 10000.

There is no reload message. The server refills `+0x74` within the same shot and never waits (`0x66980`); the pause is the client's animation.

Message `0x68` tells the client a value: b type (1 ammo, 2 health, 3 armour, 4 weapon given, 5 weapon picked up), b slot, f value (`0x3f4e0`, `0x6bc80`).

A multiplayer spawn (`0x3e8a0`) clears all guns (`0x6c170`), then gives slots 13 and 0 with 50 rounds. Melee slots 9 to 12 and 22 stay owned.

## What the server checks

| Message | Refused when | Not checked |
|---|---|---|
| `0x85` fire, `0x411b0` | dead (`+0x1e8`); `+0x3a` set (spectator, guess, `0x3e240`); `+0xfd` set (a one-shot animation is playing, guess, `0x12e50`); slot > 0x16, no weapon or not owned; message id is not the current weapon; ammo < 1 | refire time, clip, reload, select time, distance of the origin |
| `0x82` change, `0x3f4c0`, `0x6bf00` | slot > 0x16, no weapon, not owned | ammo, timing, mech weapon on foot |

With `+0x430` (chase view) set, the server replaces the origin with its own.

**A change on the client** (`cshell` `0x57290`, `0x564d0`, `0x57410`) plays the old weapon's Deselect, sends `0x82`, then plays the new weapon's Select; firing is possible after both. The client also requires ammo (`0x57080`) and allows only the tanto as melee on foot (`0x28370`).

**So a bot must itself:** wait the fire time between shots; count the clip and wait for the reload; wait Deselect before `0x82` and Select after it; hold fire at ammo 0; never select slots 0 to 12; send an origin at its own eye.

## Pickups

`PickupItem` (`0x3a850`): touch is engine message 3 (`0x3a960`), living players only.

| State | Object |
|---|---|
| Available | flag `1` (visible) and `0x10000` (touch notify) set |
| Taken, multiplayer | both cleared (`0x3af50`), the object stays; restored by `0x3ae90` after `RespawnTime` / cvar `RespawnScale` (1) |
| Dropped or spawned item | respawn time 0 (`0x3acc0`), so it is removed when taken |

`item+0x20` is the respawn time (float; 10 s without the property, 120 s for Ultra items).

A character that dies drops its current weapon as a plain `WeaponPowerup` (not for melee) with random ammo: 13: 20-40, 14: 10-20, 15 and 18: 40-80, 16 and 17: 5-10, 19: 1-5 (`0x14a00`, called at death by `0x14d10`).

### Weapons

Class `<X>Powerup`, id at `item+0x64`, ammo at `item+0x68` (touch `0x68ab0`, character `0x6b890`). **Refused only when the weapon is owned and its ammo is at the maximum.** Not owned: gives the weapon with that ammo. Owned: adds, up to the maximum. On foot only ids 13 to 22 are accepted (`0x159a0`).

| Class | Id | `Ammo` in the on-foot maps, most common first |
|---|---|---|
| `PistolsPowerup` | 13 | 300, 32, 50, 200 |
| `ShotgunPowerup` | 14 | 20, 30, 40, 300 |
| `AssaultRiflePowerup` | 15 | 65, 100, 150, 200, 300 |
| `EnergyGrenadePowerup` | 16 | 7, 10, 15, 20, 25 |
| `KatoGrenadePowerup` | 17 | 10, 20, 30, 300 |
| `MachineGunPowerup` | 18 | 59, 60, 90, 100, 150, 300 |
| `TOWPowerup` | 19 | 2, 6, 8, 10, 15 |
| `SqueakyToyPowerup` | 21 | 1000, 300 |

Respawn 30 s, a few 15 or 20.

### Health, armour, Ultra

| Class | Gives | Refused | Respawn in the maps |
|---|---|---|---|
| `FirstAid_10`, `_15`, `_25`, `_50` | health (`0x244b0`, `0x24660`) | health >= maximum | 30 s (some 45, one 10) |
| `PowerSurge_100` (one, OF_LOST_CAT) | health 100 | same | |
| `BodyArmor_50`, `_100`, `_200` | armour (`0x246e0`, `0x24750`) | armour >= maximum | 20 s (two 10) |
| `ArmorRepair_100` (one, OF_LOST_CAT) | armour 100 | same | |
| `UltraHealth` | health +100, up to 200 (`0x5cc20`, `0x24560`) | never | 300 s |
| `UltraRestore` | full health and armour | never | not in the maps |
| `UltraDamage` | damage x 3, 30 s (`0x24030`) | never | 120 s |
| `UltraReflect` | damage goes back to the attacker, 30 s (`0x24030`) | never | not in the maps |
| `UltraSilencer` | no fire sound for others, 30 s (`0x411b0`) | never | 300 s |
| `UltraStealth`, `UltraNightVision` | 30 s | never | not in the maps |
| `UltraShield` | 30 s, effect not found | never | 300 s |
| `UltraInfrared`, `UltraPowerSurge` | nothing on foot (`0x5d390`) | ignored | |

In the maps: UltraDamage in COMM2, NIZCORPSES, RESEARCH; UltraHealth in 8 maps; UltraShield in NIZCORPSES; UltraSilencer in LOST_CAT, RESEARCH. Amounts are clamped to the maximum. Timed effects: 8 entries at player `+0xd4`, id at entry `+4`.

## Health and armour on foot

| | Start | Maximum | Player offset (value / maximum) |
|---|---|---|---|
| Health | 100 | 100 (200 with `UltraHealth`) | `+0x1dc` / `+0x1d8` |
| Armour | 50 | 200 | `+0x1e4` / `+0x1e0` |

Getters `0x3bd00`, `0x3bd40`, `0x3bd80`, `0x3bdd0`, set in `0x3f240`. Armour absorbs damage x (0.25 + 0.625 x armour / maximum), at most what is left; damage type 6 ignores it (`0x23b00`).
