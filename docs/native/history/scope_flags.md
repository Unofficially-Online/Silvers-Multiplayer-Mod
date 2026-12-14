# Scope flags: history

The module: `src/native/engine/core/scope_flags.h` (was `lockstep_scope_flags.h`).

## Fewer stack walks, the same answers (5 Dec 2026)
Two questions were answered by a stack walk at every call; in a profile of a battle with the players far apart the
walks took 1.0 of the 1.25 ms a step:
- view_ui_scope (view points): is the frame thread inside a camera event (a return address in the camera's context
  change), the UI's Move or the render's Move? Asked at every attention evaluation no flag has classified, and by the
  animation clock for every sequence it may hold.
- animl_local_context (animation listeners): is a cache build (Component::BuildCache) on the stack?
Each is "is function F active on this thread". A return address in F's body is on a thread's stack only while F is
active there, so a counter that goes up at F's entry and down at its exit says "not active" exactly, with no walk.
The module counts three functions (the camera context change, BuildCache, the render's Move); the UI's Move has one
already (the replay's entry hook). While a counter is not zero the walk runs as before and decides, so the flags only
spare a walk that could find nothing.

Each entry jumps to a wrapper that counts on the frame thread and calls X4's function through a trampoline; other
threads pass through. An exception that unwinds through the wrapper counts down too (__finally). The three
functions take their arguments in registers only (BuildCache's third in xmm2), so the wrapper reads no stack
argument.

## When the counts can be trusted
The counts start when the hooks are installed, and the UI's arming code runs inside a frame, so an activation from
before the hooks has no count. The flags are trusted from the first entry of the UI's Move on the frame thread after
the install whose stack, walked to the thread's root, holds none of the three bodies, and for that thread alone. The
view question also needs the replay's hook.

## Checked
Every 256th spared walk is made anyway and compared ('verify' compares every one). A difference counts as a failure
(an ERROR row through the degraded watch), the walk's answer is given, and the flags are not used again in the
session. The entries are pinned (the same pins as the region camera's, the listeners' and the render split's),
written with every other thread suspended and none inside the entry's first instructions, checked every gate tick
and restored at the stop.

## 'active' (default since its proof)
In 'active' mode the cache question is also answered while a cache build is active: its count says the function is on
the stack, which is what the walk looks for (its frame lies some ten frames up; the walk reads 32). Every 256th such
answer is walked and compared too.
