# Body mass census: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/body_mass.h`. Newest last.

## 8 Nov: the census

A ship's two physics bodies are dynamic (Jolt's EMotionType at Body `+0x78` = 2; `+0x76` is the body type, `+0x77`
the broadphase layer). Their shape is X4's defined-mass shape: a Jolt decorated shape (type 2, subtype 0x11, at Shape
`+0x18/+0x19`) over a mutable compound (type 1, subtype 8, the decorated shape's inner shape at `+0x20`). The body's
user data (`+0x50`) is its physics record; record `+0x3a` = 1 marks the second body, whose mass properties are fixed
when it is created (the parts' NotifyShapeChanged updates the mass only when `+0x3a` is 0, as for the first body).

Created while the compound is empty, Jolt's SetMassProperties falls back to a sphere of radius 1 at the body's mass:
the inverse inertia 2.5 * mInvMass (MotionProperties `+0x58`) on four lanes (`+0x20..+0x2c`) and the identity rotation
(`+0x30..+0x3c`, x y z w = 0 0 0 1). The lane is computed as `2.5f * mInvMass`, which matched Windows' real words for
the seven fixture ships at tick 2. Should a census ever show differ > 0, first check whether that body's words are
another rounding of the same sphere (1 / (0.4 * m), say) before suspecting a race.

The census walks every body of a Jolt BodyManager (mBodies: size at `+0`, elements at `+0x10`; a free slot holds an
odd value) and counts bodies, dynamic ones, fixed-mass bodies of that shape (seen) and, of those, the ones with and
without the fallback (fallback, differ), and the bodies of that shape whose mass follows their parts (updated). On
Windows differ is 0 when every second body was created empty; on Linux the key keeps it 0.

The same day the motion type was found at Body `+0x78`, and the second body identified by record `+0x3a` = 1.

## The manager

The BodyManager is reached as in body_state: record `+0` the owner, `+0x18` the scene, scene `+0x20` the physics
system, the system's no-lock body interface (Windows `+0x1b8`, Linux `+0x140`), its `+8` the manager.
