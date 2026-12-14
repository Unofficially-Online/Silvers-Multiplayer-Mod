# Body order: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/body_order.h`. Newest last.

## 29 Oct: bodies in heap-address order

Objects that need physics bodies (attention and parent changes: U::Destructible slots 144/146/148 and U::Positional
slot 700 call the enqueue `0x51c790`) are queued in one global set (head `0x2f5dfd0`, count `0x2f5dff8`) ordered by
the raw object pointer: the insert `0x86a320` compares node `+0x20` with the pointer. UniverseFrameUpdate calls the
pass `0x83e960` at `0x9fe427`, before both Scene::Step calls. Under TryEnterCriticalSection(`0x3949b98`) it walks the
set in ascending address order and per object drops its current bodies (`0x841110`, called at `0x83ed63`, when the map
`0x2f5e340` holds a record) and creates its bodies (`0x840fd0` at `0x83ed85` -> U::Destructible::CreateBody `0x51b730`
-> XPhys::CreateBodyRecord `0xbe550` -> Jolt BodyManager::AddBody: the next BodyID of the free list), then clears the
set. Objects queued in one frame, like the ships of a fixture spawn, so took their BodyIDs, broadphase and active-list
places in heap-address order, which is local to a process; the physics step then solved their contacts in another
order (physics_trace).

## The fix

In admitted frames on the MoveWorker the pass call goes through `border_pass`, and the two calls inside the walk
through `border_remove` and `border_create`, which record the object (holding a reference, `+0x40`) instead of acting.
When the original pass has returned (its set cleared), the recorded objects run in portable order, each its drop and
then its creation, under the pass's own recursive lock, and the references are released as the set releases its own
(`+0x40`, state `+0x44` 2 -> 3, slot 0 of the `+0x38` base). Portable order: saved ID, created ID, then objects created
in this frame by their MoveWorker creation order (the created identities' pending list), then any other object in
native order (counted as unordered). A call outside the pass, on another thread or in a loading frame runs natively.
'observe' records the same rows and keeps X4's order. Pins: the pass, its two callees, the enqueue, the set insert and
the call site; any change, a full record list or a fault stops the gate (134).

## Later

It did not remove the class of split it was made for; the session defaults list it with the experiments, off.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
