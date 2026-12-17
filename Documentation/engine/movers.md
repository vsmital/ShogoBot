# Movers: doors, lifts, triggers

Build shogo-43ccc209, read from disassembly on 2026-12-17; **every entry is `candidate`** (nothing recorded in a run). RVAs are `object.lto` unless `server.dll` is named.

`Lift`, `RotatingDoor`, `DestructableDoor` derive from `Door` (class records `0xafce8`, `0xbe0f0`, `0xa8dc8`, parent `0xa97f0`). `Lift` has no code of its own: its vtable `0x86b44` differs from Door's `0x82de4` only in the destructor; only its property defaults differ (StateFlags 17, `0x35872`). `DestructableDoor` is a Door plus a damage aggregate at +0xb0 (`0x25900`).

## StateFlags

Stored as a float property of type 6 (long int); read with ServerDE +0x128 `GetPropLongInt`, which converts float to int (`server.dll` `0x2371c`), then OR-ed into the door's +0x94 (`0x284d4`). Only these bits are ever tested:

| Bit | Meaning | Evidence |
|---|---|---|
| 1 | Opens on touch: the door creates its own `Trigger` object. Without it only a message opens the door | `0x28a0c` -> `0x28a50` |
| 2 | Starts at the far end: the ends are swapped and the object is moved at load, so it rests at `Pos + MoveDir*MoveDist` and "opens" to `Pos` | `0x28991` |
| 4 | Toggle: stays open until another `TRIGGER` (accepted once OpenWaitTime has passed) | `0x2880a`, `0x28cca` |
| 8 | Stays open: `TRIGGER` does not close it, only `TRIGGERCLOSE`. Bit 4 is tested first, so 12 acts as 4 | `0x28cca` |
| 0x10 | No reversal: a touch or `TRIGGER` while closing is ignored, and the own trigger is unlocked only when fully closed | `0x287fc`, `0x2903a` |

There is no "locked" bit: a door with bit 1 clear is locked unless something sends it `TRIGGER`. Bit 2 has no useful effect on a RotatingDoor.

Values in the on-foot maps: 0 message only, closes by itself; 1 touch, closes by itself; 4 and 12 message, toggle; 8 message, stays open; 17 touch lift; 19 touch lift that rests at the far end.

## What opens a door

| Way | Detail | Evidence |
|---|---|---|
| Touch | Only through the own `Trigger` (bit 1). The door itself has no touch handler | `0x29240` handles messages 0, 1, 2, 7, 8 |
| Message 1000 (`MID_TRIGGER`, one HSTRING) | `TRIGGER` -> `0x287e0`, `TRIGGERCLOSE` -> `0x28860`; case is ignored | `0x293f0`, `0x29370` |
| Use key | **None.** No client message or command reaches a door: `OnCommandOn` handles only commands 0xc and 0x62, neither of which opens anything | `0x4ce60` |

The own trigger: half size `TriggerDims`, or, if that is 0 0 0, **the door's half size + 1 unit on each axis** (`GetObjectDims` + 1.0, `0x28a50`). It is centred on the door, attached to it, has a re-trigger delay of 0.001 s, and sends `TRIGGER` to the door's **name**, so every object of that name gets it (`0x4a090` uses `FindNamedObjects`). `AITriggerable` filters only `BaseAI` classes, not `CPlayerObj`.

## States and motion

State at +0x98: 1 closed, 2 closing, 3 open, 4 opening. Dispatch `0x28c30`.

| From | To | When |
|---|---|---|
| closed | opening | `TRIGGER`, if CloseWaitTime has passed since it closed |
| opening | open | end reached; `TRIGGER` is ignored meanwhile |
| open | closing | OpenWaitTime + 0.001 s later (bits 4 and 8 clear). Another `TRIGGER` restarts the wait |
| closing | opening | `TRIGGER`, if bit 0x10 is clear and CloseWaitTime has passed since it opened |
| closing | closed | end reached |

- **Closed is the map position `Pos`**, except with bit 2. Open = `Pos + normalised MoveDir * MoveDist` (`0x288a0`).
- **OpenWaitTime 0 means it closes again at once**, not that it stays open. CloseWaitTime is the minimum time before the next opening, 0 = none.
- MoveDelay waits before the motion **in both directions** (`0x28df0`, `0x290b0`). Rotating doors ignore it.
- Speed in units/s; ClosingSpeed 0 = Speed (`0x28760`). Waveform 0 is constant; with x the fraction travelled, the speed is `S * (0.1 + f)`, f = sin(pi x) for 1, cos(pi x / 2) for 2, sin(pi x / 2) for 3 (`0x282c0`). Waveform 1 therefore takes about 1.9 times MoveDist / S.
- MoveDist 0: it never leaves its place (the "fixed" doors are walls, or scenery).
- RotatingDoor: from the map rotation to map rotation + `RotationAngles` (degrees about x, y, z) about `RotationPoint`; Speed in degrees/s (`0x50100`, `0x4ffbe`).
- The own trigger is locked while opening and open, unlocked when closing starts (with 0x10: when closed).

## Lifts

| Flags, MoveDir | Rests | On touch |
|---|---|---|
| 17, 0 -1 0 | top (`Pos`) | goes **down**, waits, comes back up |
| 17, 0 1 0 (QUAKER) | bottom (`Pos`) | goes up, waits, comes back down |
| 19, 0 -1 0 | bottom (`Pos - MoveDist`) | goes up to `Pos`, waits, comes back down |

- The trigger surrounds the lift by 1 unit and moves with it: standing on it and touching its side both start it. It cannot be called from the other end except by a separate `Trigger` (RESEARCH lift311, lift666, liftdads, xhiles1; COMM2 Lift2).
- It returns by itself, occupied or not. On RESEARCH OpenWaitTime is 0 and MoveDelay is 1: 1 s to leave at the far end.
- After a round trip a rider starts it again only by moving (see touch below).
- The server carries whoever stands on it: `MoveObject` moves all objects in the mover's standing list by the same offset (`server.dll` `0x15d53`, list at object +0xc4, "standing on" at +0x98). The player becomes a rider when one of its own moves collides downwards with the lift (`0x15a05`). The player's flags (`0x4f208b`, `0x10710`) do not have "don't follow standing" (0x800000).

## Blocked by a player

Neither reversal nor crush damage.

- A mover pushes an object whose blocking priority (object +0x6f) is lower than its own (`server.dll` `0x28a8b`). A door sets 255 (`0x288a0`, ServerDE +0x208); a player gets mass * 0.00255, 5 on foot (mass 2000: `0x23930`, `0x3bc70`). So **the door pushes the player**, and a player never pushes a door.
- If the player is squeezed against something, the door stops there, keeps its state and tries again each update; the player gets message 6 (crush) (`server.dll` `0x16916`).
- Crush damage (20) needs 1.15 * player mass < door mass (`0x24940`): 2300 against a door's 30, so none on these maps.
- A rotating door turns anyway and throws the player out of the way (`server.dll` `0x17e5c`).

## Trigger

Activated by any `CBaseCharacter` touching it, players included (`0x593f0`), by `TRIGGER`, or by `TimedTrigger`. `LOCK` and `UNLOCK` set its lock (`0x58d10`).

| Property | Meaning |
|---|---|
| `Dims` | **half size** (passed to `SetObjectDims`, `0x595b0`) |
| `TargetName1`..`10`, `MessageName1`..`10` | message to all objects of that name; `Trigger` to a door or lift opens it |
| `PlayerTriggerable` 0 | players cannot activate it (52 of the 112 in the on-foot maps) |
| `SendDelay` | time from the touch to the messages (`0x59750`, `0x597a0`) |
| `TriggerDelay` | pause before it can be used again. **0 = works only once per world**: it is re-armed by an update scheduled after this delay, and 0 schedules none (`0x59810`, `server.dll` `0x1ec69`) |
| `ActivationCount` | messages go out on every n-th activation; 0 as 1 |
| `Locked`, `UnlockKey` | ignores touches; with a key it asks the player for it (`0x59500`) |

**Touch needs motion**: the engine reports a touch only when one of the two objects moves 0.01 units or more and their boxes overlap (`server.dll` `0x15d53`, `0x16740`). A player standing still in a trigger does not activate it again.

## Offsets

| Object | Offset | Field |
|---|---|---|
| Door, Lift | +0x08 | engine object |
| | +0x30 / +0x48 | MoveDir / TriggerDims |
| | +0x54 / +0x60 | open position / closed position (vectors, after bit 2) |
| | +0x6c / +0x7c / +0x70 | Speed / ClosingSpeed / MoveDist |
| | +0x74 / +0x78 / +0x84 | OpenWaitTime / CloseWaitTime / MoveDelay |
| | +0x80 / +0x88 | time the motion started / time it opened or closed |
| | +0x94 / **+0x98** | StateFlags / **state** |
| | +0x9c / +0xa0 / +0xac | Waveform / own trigger (engine object) / Mass |
| RotatingDoor | +0xc8 / +0xd4 / +0xf4 | open / closed / current angles (radians) |
| Trigger | +0x14 / +0x18 | armed (byte) / TriggerDelay |
| | +0x24 / +0x4c | target names / message names, 10 HSTRINGs each |
| | +0x80 / +0x88 / +0xa8 / +0xd8 | PlayerTriggerable / locked (bytes) / SendDelay / Dims |

## Open

- Nothing here was checked in a run: the state values, the carrying of a bot and the push are the first to record.
- How a destroyed DestructableDoor leaves the world.
- The on-foot mass of 2000 is the non-mech branch of `0x3bc70`; not read at run time.
