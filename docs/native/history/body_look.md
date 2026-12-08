# Body look: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/body_look.h`. Newest last.

## 3 Dec: a jump gate that did not jump

On a round trip through a jump gate, player 1, teleported back from another sector, flew through the gate's plane
with no jump. The tool shows an object's physics bodies as X4 keeps them: its two XPhys records (`+0x260` = 0,
`+0x268` = 1) and, for a U::TriggerObject (a gate, an accelerator), its trigger record (`+0x410`, made by `0x64fd10`
from TriggerObject slot 904, in the scene slot 943 answered then, at the object's transform relative to that scene's
anchor at that time).

Each part: the scene (A, B, C.. the view scenes' own, U the universe's, ? another), the scene's anchor zone (by
portable key, else runtime ID) and whether it is in the object's cluster, the Jolt body's motion type (`+0x78`: 0
static, 1 kinematic, 2 dynamic) and position (`+0x00`, its centre of mass), the position a body made now would have
(the object relative to the anchor: GetTransformRelativeTo `0x3db8a0` at the calling thread's game time, as `0x64fd10`
and Destructible slot 904 take it), and the distance between the two.

A body whose distance is far beyond its shape's centre of mass sits in another frame than its scene's anchor: the
anchor moved into another cluster without a rebase (`0x97e4c1`: X4 rebases a scene's bodies at an anchor move only
inside one cluster) while the body lived on.

The text ends with the object's attention (`+0x1ec`; physical from 5) and which record words are set: a part "none"
with its word set is a record whose body the scene does not hold. GetTransformRelativeTo's head is pinned as
determinism/attention/ship_bodies.h pins it; "want=none" when it is not X4's or the thread has no game time.
