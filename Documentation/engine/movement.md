# Player movement on foot

How `cshell.dll` moves the local player, for build `shogo-43ccc209`. Everything here is `candidate`: read from disassembly, not yet observed in a run. Units are world units and seconds. "Derived" marks arithmetic on the constants.

## Client frame

`0x13f00` runs once per frame with dt = frame time, capped at 0.1 s: `0x122e0` (keys to control bits `MM+0x4c`), `0x12ac0` (velocity and acceleration), `0x13d70` (ground stop), `0x13c20` (engine `UpdateMovement`, then `MoveObject` if the offset is above 0.1). `0x14670` writes the body of message `0x64`: stamp, position, velocity as 3 words, on-ground byte (`MM+0x63`). `MM` is the client's movement object.

## Parameters

The server sends them in message `0xd4` (`object.lto` `0x3d900`, read by `cshell.dll` `0x13fa0`).

| Player (server) | `MM` | On foot, multiplayer | Source |
|---|---|---|---|
| `+0xb0` walk | `+0x80` | 250 (200 x 1.25) | `0x3b720`, copied by `0x3d7a0` |
| `+0xac` run | `+0x84` | 500 (400 x 1.25) | same |
| `+0xa8` swim | `+0x7c` | 175 | constructor `0x10650`, cvar `SwimVel` |
| `+0xa4` ladder | `+0x88` | 400 | constructor, cvar `LadderVel` (`0x40cb0`) |
| `+0xb4` jump | `+0x74` | 550 | |
| `+0x374` jump multiplier | `+0x78` | 1.0 | cvar `PlayerJumpVelMult` |
| `+0xa0` acceleration | `+0x64` | 1500 | constructor |
| `+0x370` multiplier | `+0x8c` speed, `+0x68` acceleration | 1.3 | cvar `RunSpeed` |
| friction (engine) | `SetFriction` | 5.0 | `0x3b690` returns 5.0 on foot, set at `0x3f430` |

Gravity is (0, -2000, 0) (`server.dll` `0x20cbc`, `Client.exe` `0xec6c`).

## Walking and jumping

| Rule | Value | Where (`cshell.dll`) |
|---|---|---|
| Speed cap | (run key ? run : walk) x 1.3 = 650 / 325, horizontal only; applied before accelerating | `0x12ac0` |
| Acceleration | 1500 x 1.3 = 1950, doubled with the run key (3900), halved while ducking | `0x12ac0` |
| Direction | forward flattened to horizontal, plus right | `0x12ac0` |
| Air control | full: same acceleration and cap, no friction | `0x12ac0` |
| Ground stop | horizontal speed falls by 2 x run = 1000 per s on the ground, also with keys held | `0x13d70` |
| Engine friction | on the ground only: v = a/f + (v - a/f) e^(-f dt), f = 5 | `Client.exe` `0x36b50`, `server.dll` `0x151a5` |
| On ground | standing on an object with normal.y >= 0.76 | `0x128e0` |
| Jump | v.y is **set** to 550 x 1.0: on ground, not in liquid, key not held the previous frame | `0x13413` |

`RunSpeed` is the server's setting: 1.3 in `ShogoSrv.cfg`, 1.0 in a new game of the host menu. Steady running speed = 600 x `RunSpeed` - 200. Observed on a real client: about 585 at 1.3, 400 at 1.0. `WorldTimeSpeed` only moves the day and night colours (`object.lto` `0x4e0f7`).

Derived: 190 walking at 1.3; jump apex 75.6 (air time 0.55 s).

The engine does not slide a standing object on slopes under 45 degrees.

## Volumes

The client learns its volumes from the server: message `0xd4`, flag 8, at most 3 entries of code, current, a float and hidden. The server gets the list from `ServerDE+0x270` (container objects) and the code from `ServerDE+0x26c`, so a bot can ask directly.

Codes (`object.lto` class constructors, `+0xa0`): BlueWater 1, DirtyWater 2, ClearWater 3, CorrosiveFluid 4, Kato 5, LiquidNitrogen 6, PoisonGas 7, Smoke 8, Electricity 9, EndlessFall 10, Wind 11, ZeroGravity 12, Vacuum 13, **Ladder 14**, TotalRed 15, TintScreen 16. Codes 1 to 6 are liquids. Each volume that is not hidden adds current x dt to the velocity.

| | Ladder (`0x12750`) | Liquid (`0x124c0`) |
|---|---|---|
| Gravity | off (flag `0x20000` cleared) | off, but acceleration.y -200 (slow sinking) |
| Cap, 3-D | 520 with run, 260 without | 227.5 with run, 113.75 without |
| Drag | 5 x 400 = 2000 per s | 175 per s |
| Forward / back | along the view **including pitch** | same |
| Jump / duck key | accelerate straight up / down | same |
| Strafe | free | free |

- **Ladder:** it is free flight in the volume. Level forward does not climb: look up, or hold jump. Nothing holds the player to the ladder, so pushes and strafing move it sideways. Without keys it hovers.
- Climb with the run key. Derived: walking acceleration (1950) is below the drag (2000).
- **Leaving a ladder:** gravity returns on the next frame and upward speed is kept (derived: up to 67 units more). Forward is horizontal again, so the player walks off the top.
- **Leaving water:** with the camera above the surface, jump sets v.y to 550 while still in the volume.

## Stair step

**Step height = half of the half height: 22.55 for a half height of 45.1.** It is hard-coded in the engine; there is no `SetStepHeight`. Object flag `0x40000` enables it. The client object has it (`0x62000`) and so does the server player (`0x4f208b`, `object.lto` `0x10710`), so a server-side `MoveObject` steps too.

`server.dll` `0x290e`, called from `0x1623c` for world geometry (same constants in `Client.exe` `0x12bc5`-`0x12c9e`):

```c
if (stairStep) {
    offset.y = -(half.y * 0.75);  dims.y = half.y * 0.25;   // feet .. feet + 0.5 half.y
    StepPass();                                             // 0x37b5
    offset.y =   half.y * 0.25;   dims.y = half.y * 0.75;   // feet + 0.5 half.y .. head
}
CollidePass();                                              // 0x1feb, 0x2eb8
```

- The step pass lifts the object out of every polygon it touches with normal.y > 0.3, unless the object moves away from it (v.n > 0). An object rising in a jump therefore does not step.
- Only the upper box hits walls, so a ledge up to 22.55 above the feet never blocks.
- Object against object (`0x16cb8`) has no step.

## Fall damage

Applied by the server, from the collision. **On foot: from a landing speed of 1500 (derived: a fall of 562 units), damage = 0.05 x speed, so 75 at the threshold.**

| Step | Evidence |
|---|---|
| Force = 0.01 x mass x speed into the surface | `server.dll` `0x3b6a` (constant `0x421fc`) |
| Mass on foot = 2000 | `object.lto` `0x3bc70`, set by `0x238d0` |
| Damage if force >= 15 x mass | `object.lto` `0x24a20`, world branch |
| Damage = 5 x force / mass, type 4 (message `0x3e9`) | same |
| Server velocity comes from message `0x64` and is integrated between messages | `object.lto` `0x41010`, `server.dll` `0x1ecdb` |

Armour and upgrades change the final amount (`0x23b00`, `0x24030`). The landing speed is the one the server object has when its own move hits the floor: a bot moved with zero velocity takes no fall damage.

## Open

- Whether the engine tests containers with the object's centre or its box.
- Fall damage needs a recorded run.
- `shell+0x144` disables the run speed; its meaning is not settled.

## Drowning

A player touching liquid dies after 35 s, as a suicide. Observed on 5 bots in UNDERGROUND (33 to 35 s); the code was not read.
