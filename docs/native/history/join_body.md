# Join body: history

Why a joiner's physics bodies are overwritten with the session's. The module:
`src/native/engine/session/join/join_body.h`. Oldest first.

## Bodies the census does not read (4 Nov 2026)

In late-join tests every census row was equal at the step after the join, but the declared state still differed on
two fixture actors' physics bodies, which the census does not read. One actor's first body had the session's inverse
mass but another inverse inertia diagonal and inertia rotation, about 1% apart. A body's mass properties are made
once from the compound shape where its parts were when the body was made: on the session at boot, on the joiner at
its load. The wreck actor's body had another pose (z 2 ulp, and the rotation), other velocities and another
pre-step transform. A body the joiner's load made from the component's transform sits where the shape and the pose
were at the load, not where the session's integration took it.

## What is captured and written (package version 13, section 50)

Every `U::Destructible` (its census class has a hull) with an XPhys record at `+0x260` / `+0x268` (record 0 / 1)
gives one record. The body is found by the chain of `determinism/physics/body.h`: record owner, scene, system
`+0x1b8`, body interface `+8`, manager, body by BodyID, and the body's ID and user data checked. The record holds the
body's position and rotation (body `+0x00`, 32 bytes), the first 92 bytes of the motion properties (linear and
angular velocity, inverse inertia diagonal, inertia rotation, force, torque, inverse mass; the process-local active
and island indices after them are left out), and the record's pre-step and delta transforms (`+0x40`, `+0x60`, 32
bytes each). Records are sorted by portable ID and record number.

At the admission (main thread, no physics step running) each record's body is found the same way on the joiner's
object and written where it differs: pose, motion, and the record's transforms (counted apart). The broad phase
bounds stay the joiner's: the writes move a body by ulps, inside every bound. No body on the joiner counts as
missing; motion properties on one side only count as shape.

## Bodies the joiner has not made yet (10 Nov 2026)

Joining a new-session save, the open slot's hull sat in a sector that the joiner's load held at low attention, so
the session's record named a body the joiner's object did not have. X4 makes an object's two XPhys records from its
Move (`U::Destructible` slot 904, `0x51bb90`) once its own test and its zone's scene allow it; on the joiner that
was in the first step after the join. Those two IDs came from the shared ID route, which the session had taken long
before, so the joiner's next ID ran 2 ahead for good and the runtime IDs parted from that step on, while every later
step's allocations were equal.

Calling the maker at the admission made nothing (its test or the scene was not there yet). So the admission only
names the object, and the ID allocator routes those two IDs when X4 makes the bodies
(`determinism/creation/runtime_ids.h`, `rid_body_route`). The body's state is then X4's own from the object's
transform, not the session's, and it is still counted missing.
