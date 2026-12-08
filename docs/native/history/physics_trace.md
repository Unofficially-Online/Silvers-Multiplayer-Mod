# Physics trace: history

What the Jolt step trace found about X4's physics, and why its digests are built as they are. The module:
`diagnostics/traces/physics_trace.h` (old `lockstep_physics_trace.h`); its reader: `tools/dev/census_physics.py`.
Oldest first.

## Spawned ships parted in motion (29 Oct 2026)

In a stress fixture, the ships spawned at tick 15 parted in motion by the tick-60 digest in 6 of 7 runs, with every
random draw, event and per-tick row of ticks 1..60 equal. Their motion goes through Jolt every frame:
`XPhys::Scene::Step 0xba600` sets each body's velocity from its controller (the pre-sync loop), calls
`JPH::PhysicsSystem::Update 0x13d3460` at `0xba8f0`, and writes each body's velocity and pose back into its controller
(`0xbfb00`).

## Physics runs on one thread, in one order

`XPhys::XJobSystem` (vtable `0x2a2aba0`) never hands a ready job to a worker. `QueueJob 0xc5a80` forwards a job to
JobThreadManager only when its dependency count (`+0x54`) is not zero, which it never is when Jolt queues a ready job
(`CreateJob 0xc5960` queues at count 0; a forwarded job already taken is a no-op for the worker's `0xb4100`, a CAS from
0 to executing). `Barrier::Wait 0xc5dc0` runs the first ready job of its queue on the waiting thread, in insertion
order. So every physics job, and every contact callback (XContactListener `0x2a2ab48` slots 2 and 3 ->
`0xb7230`/`0xb7250` -> RecordContact `0xb75a0`), runs on the MoveWorker inside Scene::Step in one order.
RecordContact's unlocked map sums, and its GetTransformRelativeTo at TLS `+0x300`, see the MoveWorker's game time. The
lead that contact callbacks ran on other threads was refuted this way; the fixture contact observer never saw another
thread either.

## What can still differ: BodyIDs

With `mDeterministicSimulation` (system `+0x2ac`, the constructor default that `Scene::Init 0xc6890` keeps) each
island's contact constraints are sorted by a hash of (BodyID, SubShapeID) pairs, and a pair of equal motion types is
oriented by BodyID (ProcessBodyPair). The same bodies under other IDs are solved in another order. IDs come from the
body manager's free list in creation order (`determinism/physics/body_order.h`).

## The record

The call at `0xba8f0` goes through a stub to `ptrace_update`, which hashes every body of X4's step list (system
`+0x680`/`+0x690`, filled by GetBodies `0xb4540` in this step) before and after the original Update. Per body with a
portable key (saved or created): its BodyID and layer (ids), active-list index (active), flags, compound child order
(shape), mass properties (mass), motion type, pose and velocities (pre, post), each an order-independent sum; created
bodies also on their own. The body manager's slot count, body count and free-list head say whether the next IDs
agree. The two listener slots go through `ptrace_added`/`ptrace_persisted`, which hash each callback with a portable
side (identities in Jolt's order, sub-shape IDs, manifold, settings after the original) into a set and an ordered
digest, and count callbacks off the stepping thread (foreign, 0 expected) or outside a step (stray). Nothing is
written to the engine.

A body's owner: the record is Body `+0x50` (user data), the component is the record's first word, and the record is
the component's main (`+0x260`) or second (`+0x268`) one. Body layout: `+0x00` position, `+0x10` rotation, `+0x48`
motion properties (`+0x00` linear, `+0x10` angular velocity, `+0x20` inverse inertia, `+0x58` inverse mass, `+0x70`
active index), `+0x70` BodyID, `+0x74` object layer, `+0x78` motion type, `+0x79` flags.

Jolt's body flag 0x08 (InvalidateContactCache) is set by a shape change and cleared by the step, so it is digested
in flags, not in ids: one run parted only on it, at ticks 1 and 7, one shape refresh a frame apart on two static
bodies.

## Compound child order (29 Oct 2026)

With the trace for 90 ticks, the parting runs first differed in the tick-16 step: BodyIDs, flags and inputs of all
182 created bodies and every contact's bodies, manifold and settings agreed, but the SubShapeID on one destroyer's
hull was child 0 on one client and child 8 on the other, so Jolt's contact sort key and the two destroyers' solve order
differed. A part whose collision file is not loaded when the ship is built gets a stand-in child, and children were
appended in the order their files finished on the asset loader thread. The shape digest is therefore per child in
index order: its class (vtable RVA), sub-type, position and rotation (top-level compound: Body `+0x40`; a decorated
shape, type 2, has its inner shape at `+0x20`; a compound, type 1, has its count at `+0x50` and an array of 0x28-byte
entries at `+0x60`). The fix is the shape order (`native_gate_shape_order`, now a default: collision files loaded
before the part is built). A mass digest was added the same day.

## Child rows, saved rows, a row window (29 Oct - 1 Nov 2026)

With identical shape refresh schedules a test still parted on shape at tick 2. PHYSICS_CHILD rows name, per child of
each keyed body's compound, its index, class, type and sub-type, the part it stands for (the child shape's `+0x28` ID,
the component `0xc2c00` poses it from), its position and rotation words and user data. They named the player scout's
two guns, aimed by the local crosshair, as the only differing children. Because that body parted the step digests from
tick 2 on, saved bodies got body rows too, so another differing body is named directly. The row window (body and
contact rows only from tick A) was added for a wreck that parted at a late tick, so its rows do not need every body of
every earlier tick.

## Later

The trace has served later physics desyncs as a general census: the view scenes (30 Oct) made scenes C and D, which
the trace reports as scenes 4 and 5; the body watch (25 Nov) hangs its hardware write watches on the trace's step
list.
