# Health watch: history

Why the health watch was made, what it found, and the X4 layout it reads. The module:
`src/native/engine/diagnostics/watches/health_watch_win.h`. Newest last.

## The split it was made for (3 Dec 2026)

A live two-player game split at tick 30600. A medium trader lost its shield at 28971 and hull from 29121 on, and
player 2's PC stored another hull than the host's for the same inputs. The watch was added to name the code that
computed the damage.

The hull is a double at object `+0x280`. The shield's stored value is a double at `+0x68` of the object's shield group
(object `+0x290`). A world hash watch (`native_gate_world_hash_watch`) names the object; the watch finds it again at
arming through the runtime-ID map (`g_UniverseIDMap 0x6cf1500`, `U::ComponentRegistry::Find 0xced70` with flags 4), as
the world health rows do.

## Execute mode (3 Dec 2026)

The hull rows showed the damage came from an area damage sensor's handler: `0x87c380` calls ApplyDamage `0x51f7f0` at
`0x87cd20`. In execute mode DR2 traps before that call and DR3 watches the hull. A trap whose `rbx` is the watched
object keeps the sensor (`r15`), up to three of its parents (`+0x70`) and its owner (`+0x120`) as vtable RVA and ID, the
sensor's duration, radius, damage and due fields, the two factors in `xmm6` and `xmm7`, the damage source on the stack,
the sensor and target positions, and the thread's two game times (`r13` is the TLS block, `+0x300` and `+0x328`).
Calls for other objects resume at once with the resume flag set.

Found: the trader's hull damage came from one area damage sensor owned by an engine, and replays from slot 1 and
slot 2 with their views far apart gave identical rows, which pointed away from the damage code.

## The cause and the fix (3 Dec 2026)

The effect distance setting differed between the two profiles (0.30 and 0.50). X4 culls a short effect farther than
its visible distance at creation, and a created effect draws placement random numbers inside an event's delivery.
One client created 121 fewer effects by tick 27920, and the census split at 30600. The fix: the simulation's effect cull
uses 0.5 on every client, whatever the profile or the options menu says.

## How it was armed

The Lua that armed the watch lived in a local replay overlay, never in the repository. No tool, doc or probe line calls
`gate.health_watch`.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
