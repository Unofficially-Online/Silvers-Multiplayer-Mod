# UI holds: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/replay/ui_holds.h`. Newest last.

## One small ship more on one client (17 Nov)

Two scripted clients at a station, in the undock test, while the PC was short of memory: from tick 3129 client 2 had
one small ship more than client 1, for good. One more Ship (ShipSmall::vfunc612), its engine and weapon, a pilot made
by a script, one more instance of every NPC state machine cue, all through U::MT::MassTrafficBehavior::vfunc20
(0x897440) from 0x8bfb40, the routine that makes a mass traffic member a real ship. The world part differed at the
next census (one object more), the runtime ID word from that tick on.

## What X4 does (9.00, pinned)

- 0x8bfb40 takes a ship of the member's macro out of a reuse cache (a tree at image 0x2f5f190, macro to ship) and
  builds one (0x133d70) only when the cache has none. A real traffic ship that leaves goes back into the cache:
  U::Ship::vfunc336 (0x7cda50, the handler of U::RemoveTempComponentEvent) takes a hold on it, puts it into the tree
  and takes it off its parent.
- Zone::Move's temp component update 0x8be450 decides how a real traffic ship ends. One that is in the network's set
  of held components (network +0x2d0, ID to count), or that the player camera is anchored to, stays until its time is
  up and is then killed (vfunc +0x1548, 'removed'). Any other is sent the remove event (so it goes into the cache) as
  soon as it is out of the camera's range, or when its time is up.
- The set is counted by 0x6e54c0(component, on), which calls 0x8bef90. Its callers are scripts
  (SetObjectPersistenceAction, tow, tug: the simulation, alike everywhere) and the UI: 0x8e8070 and 0x8e8210, a
  counted map at Universe +0x430 (node +0x20 component, +0x28 count). The UI's messages about a component
  (UI::ICom::Message, 0xaef620, 0xaea660, 0xade3f0) call them for every class 0x49 component they refer to. For a
  component from another temporary source (its source's class 0xe) 0x6e54c0 counts on the source instead.

So what a client's own UI happens to refer to (what its HUD or a menu shows, at each client's own time) decided in
the simulation how long a traffic ship lived and whether it was killed or kept for reuse. The caches then differed,
and the next ship of that macro was reused on one client and built on the other. An execute breakpoint on 0x8bef90 in
a client of an ordinary run saw two pairs of calls in 100 seconds, both from 0xaef620.

## The fix

The two calls of 0x6e54c0 inside 0x8e8070 (site 0x8e81c9, on) and 0x8e8210 (site 0x8e829b, off) point at a wrapper
that does nothing while the module is on. The UI's own map is counted as before, but nothing of it reaches the traffic
network or a temporary source. Holds X4 took before the arming are read from the UI's map at the arming and given
back natively when the UI lets go of them.

What it costs: a traffic ship that a player has as its target, or that a menu shows, can leave while it is shown (X4
kept it until its time was up); the target is then lost as for any ship that leaves. Not covered: the player camera
anchored to a traffic ship (a target view of one).

The sites stay ours when X4's calls cannot be put back at the stop; the wrapper then passes everything through.
