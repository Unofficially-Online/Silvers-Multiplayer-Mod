# Constraint trace: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/constraint_trace.h`. Newest last.

## 22 Nov: both gates

The battle's tick-133 state difference between the Windows and the Linux gate was the collision of two fixture
actors, whose two contacts reached the listener alike on both (CONTACT rows: manifolds, settings, bodies) and were
solved a few ulps apart. A constraint holds what AddContactConstraint made of a contact before the warm start
(normal, friction, inverse masses and inertia scales; per point the three axis parts: r1 + u and r2 cross the axis,
both times the inverse inertia, the effective mass, the spring's bias and softness, the warm-start lambda), and the
contact cache point it points at holds the lambdas the solve stored at the end of the step.

Jolt's ContactConstraint (0x360 bytes on both builds): body 1 `+0`, body 2 `+8`, the sort key `+0x10`, the world
normal `+0x18`, friction, inverse mass 1, inverse inertia scale 1, inverse mass 2, inverse inertia scale 2 (to
`+0x38`), the point count `+0x38`, up to four points of 0xc8 from `+0x40`: three AxisConstraintParts of 0x40
(non-penetration and two friction axes) and the CachedContactPoint pointer `+0xc0` (positions 1 and 2, then the
non-penetration lambda `+0x18` and the two friction lambdas `+0x1c`, `+0x20`, written by StoreAppliedImpulses).

The rows are kept raw; the text reads the cache point when the probe drains (after the frame, the step done: the
cache it points into lives until the step after next). Pointers and padding never reach the text. Rows are claimed
atomically because a job thread may solve. The same day the motion watch's ships were added (actor 100 + k).
