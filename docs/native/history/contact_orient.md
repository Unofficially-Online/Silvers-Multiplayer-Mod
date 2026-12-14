# Contact orient: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/contact_orient.h`. Newest last.

## 22 Nov: which body is body 1

Jolt orders the bodies of a pair by BodyID in five places: ProcessBodyPair `0x13d5f50` (body 1 the higher motion
type, and for equal types the lower BodyID: the narrow phase then runs in body 1's space), and the
ContactConstraintManager's GetContactsFromCache `0x13e10b0`, AddBodyPair `0x13e1b00`, AddContactConstraint `0x13e1df0`
and OnCCDContactAdded (each swaps the bodies so that body 1 has the lower BodyID: the contact caches are keyed that
way, and the constraint is built that way). A contact's arithmetic is not symmetric in its two bodies (the
non-penetration part's r1 + u reaches body 2's contact point from body 1's centre of mass, r2 its own), so the same
contact between the same bodies gives other impulses when the bodies come the other way round.

BodyIDs come from the body manager's free list in creation order: a client that loaded the world (a hot joiner) holds
other IDs for the same bodies (61 of 71 live bodies after a late join), and bodies made in one frame take theirs in
heap-address order (body_order.h), which is local to a process. The island order put each island's contacts in a
portable order; which body of a contact is body 1 still followed the BodyIDs.

## The fix

At each of the five places the compare of the two BodyIDs becomes a jump to a stub that calls the order function and
sets the carry flag from its answer, so X4's own `jae` / `cmovae` after it take the bodies in the portable order:
first bodies whose owner has a portable ID (the XPhys record body `+0x50`, its owner `+0`, the owner's ID and which of
its records `+0x260/+0x268` the body is, as island_order does) by (owner's ID, which), then bodies whose owner has
none by (the owner's runtime ID, which), then bodies without an owner by their BodyIDs as before. All five places use
the same order, so the caches stay consistent: they are keyed by the pair in that order instead of the BodyID order.
The stub saves rax, rcx, rdx, r8-r11 and xmm0-5, replays the instructions its jump displaced and jumps back.

Counted per place: calls and flips (the portable order is not this process's BodyID order); pairs with a
runtime-keyed body (the last such owner's runtime ID and vtable shown) and with an ownerless one; and the agree
digest: the sum over GetContactsFromCache's calls (every broad phase pair of a step, cache hit or not) of a hash of
the tick, the pair in portable order and whether this process's BodyIDs agree with it. Two clients with equal physics
and equal agree digests oriented every pair alike natively too; a joiner's other digest shows the pairs the native
order turned round.

Armed before the first frame on the UI thread, by every client and a joiner alike. Pins: each place's block (the
patched bytes restored for the hash). Any failure stops the gate with reason 219.

The same day: owners without a portable ID are ordered by their runtime ID (the gate keeps runtime IDs alike on every
client), only ownerless bodies by BodyID: in one session, from some tick on, one body of nearly every contact had an
owner without a portable ID. The stub writer takes the address the stub runs at, so the tick check compares a fresh
copy. 'reverse' was added as a diagnostic: every pair the other way round from the portable order, to see what turning
contacts round does to a run.

## 27 Nov

The stubs got unwind entries (x4/unwind.h), so the gate's stack walks pass through them. The Linux gate got its
twin (linux/gate_contact_orient.h); mixed Windows and Linux sessions run it on both sides.
