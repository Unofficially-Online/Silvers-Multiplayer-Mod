# Body: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/body.h`. Newest last.

## 27 Oct

Added to trace the fixture ships' physics bodies while the shape refresh draws were keyed. The path from a ship to
its body: the object's body record (`+0x260`, a second at `+0x268`), the record's X4 body (`+0x10`, BodyID at `+8`),
its physics scene (`+0x18`) and system (`scene+0x20`), the body interface (`system+0x1b8`) and the Jolt BodyManager
(`interface+8`: count at `+0`, the body pointer array at `+0x10`). The body must point back: its BodyID (`+0x70`) and
its user data (`+0x50`, the record) are compared. The BodyID itself is process-local, so the meta word holding it is
zeroed in the text.

## 8 Nov

The text names the Jolt shape's type and subtype (`Body+0x40 -> Shape+0x18/+0x19`), as the Linux gate's body text
does; for a decorated shape (type 2) also the inner shape's (`DecoratedShape::mInnerShape`, `+0x20`), and for a
compound inner shape (type 1) its sub-shape count (`CompoundShape::mSubShapes` size, `+0x50`). This part is not in
the digest: physics_bits reads only pose, motion, pre and delta.
