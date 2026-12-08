# Shape: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/shape.h`. Newest last.

## 27 Oct: the fixture bodies' shape refresh

XPhys::Body_UpdateShape (`0xbff80`, per X4 body record: refreshes the compound's part shapes and calls
NotifyShapeChanged when they changed) has its own randomized deadline: the record's shape holder keeps the next due
time at `+0x28`. The native update is kept, its random stream isolated: for a fixture ship's body record (object
`+0x260` / `+0x268`) the call runs on `actor_seed("SHAPE_UP", tick, actor, which, call)`, and the caller's word is put
back. Its entry gets a `jmp` into thunk slot 384 by one 64-bit compare-and-swap.

The first refresh is keyed by the holder's lifetime: holder constructors assign a new native ID even when the
allocator recycles an address, so (holder, ID) tells a new holder from an old one. This key is only local lifetime
bookkeeping: native IDs never enter the random stream or the portable state hash. A holder seen for the first time
is made due one step ago, so its first refresh runs in the same step on every client. Every referencing role is
remembered, including a shared holder initialised through another role, so replacing that other role does not make a
still-live holder look new. Lifetime changes of a record's body and holder are kept as rows
(native_gate_shape_lifetimes).

## 27 Oct: docking fixture

The two-player docking fixture binds two DockArea objects (vtable `0x2adbdc0`) under their anchors. Their additional
records are not in the component's two body slots: their live Jolt identity is resolved (scene A, B or the third,
times the body's object layer 0..4), and a role must be unique. Native refresh intervals also depend on view distance
and shape bounds; the optional full cadence makes a dock's holder due every step so those inputs drop out; the
native child transform and shape updates still run once.

## 28 Oct

The word is restored through an exception unwinding through X4's update (`__finally`).

## 29 Oct: re-registering a dock role

Attention changes destroy and rebuild a dock's bodies (the dock leaves and re-enters the physics scene), so a role may
be re-registered by a new record or body, but only when the registered body is provably gone from the same scene's
body manager: its slot is free or holds a later generation. The role (scene x layer) keys the stream, so
re-registration keeps the seeds. A still-live registered body (a true duplicate), the same BodyID under another record,
or an unreadable slot fails closed. Never seeded from an address or a process-local BodyID.

## 30 Oct

The step's dt comes from the gate's tick rate (native_gate_tick_hz) instead of a fixed 60 Hz step; play mode keeps no
lifetime rows.
