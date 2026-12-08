# Anim listeners: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/anim_listeners.h`. Newest last.

## The split that started it (17 Nov)

Seen once in a full mission matrix on a loaded PC, at tick 14084: 29 ticks after player 2's ship was put next to a
station, client 2 alone rebuilt that station's interior walk mesh six times in one tick. The mesh's event then made
other objects on that client only, and the two clients parted for good. Seven later full runs did not show it.

## What X4 does (9.00, read statically)

Every request for such a rebuild (0x75b440) comes from an animation state listener
(U::Animation::DockingBayFenceStateListener, CockpitStateListener, the dock area's). A listener waits on an animation
controller for a state. The controller's set-state (0x116a1f0) calls 0x1169a90 at its only call site 0x116a2ce. For
every listener waiting for the new state, that function posts a U::AnimationTickedEvent to the owner at game time plus
the sequence's remaining time, and drops the listener from the waiting list (controller +0x40 begin, +0x48 end). The
event's delivery calls the listener, and the listener asks for the rebuild.

## Measured (18 Nov)

Breakpoints on two clients over whole matrix runs: the event is posted about 313 times a run, the same on both
clients, and always inside UniverseFrameUpdate. The set-state itself runs about 167,000 times a run and not equally:
37,000 to 41,000 of the calls come from the render pass (GameRender::Move on the stack; 37,163 against 40,736 in one
run) and 1,031 from the UI. A client sets the animation states of what it draws. Such a call serves the waiting
listeners like any other. So a listener the simulation left waiting (a fence that changed state while nobody had the
model) is served on the client that starts to draw the station, at the moment its model is in. That this is what
happened in the split above is the reading that fits (one client, the one that looked, a second after it arrived).
The run was not captured, so it is not proven.

## The change (18 Nov)

0x1169a90 is entered through animl_serve. A call the frame thread makes in one of the client's own parts of the frame
(the scopes view_points knows: a presentation scope, a view call, the dispatch of a presentation ID, the render pass,
the UI's Move, a camera event) while listeners wait does not serve them. The state is set as before and the listeners
stay in the waiting list, as they do on a client that draws nothing there. The simulation's next set-state of that
state serves them on every client at the same tick. Every other call is X4's.

What it costs: a state change nobody watched is not followed by its listener (a walk mesh rebuild) at the moment a
player first sees the object.

The hook is the function's entry (18 Nov). The call site itself cannot be re-pointed: its five bytes lie across a
16-byte block, which the gate's atomic patch does not write (the first build refused to arm with why=site). So the
entry is hooked like the other entries on the slots' near page (the first instruction on a trampoline), and restored
on stop. The function and its caller's last chunk are pinned.

## Cache builds (21 Nov)

U::Component::BuildCache (0x3d4a80) runs in the simulation frame on every client (from UniverseFrameUpdate 0x9fe549 and
FlushOrphanCacheData 0x8e7de7), but publishes what each client's own cache specifications ask for, and those follow its
cameras. A publication initialises the object's animations (Positional slots 622 -> 672 -> the animation sample
0x1165f99 -> set-state). So the client that looks served waiting listeners its peer did not. In three of four full
matrix rounds, player 2's client made one or two posts more during player 2's station scan: CockpitStateListener
(vtable 0x2c78290) of two ships, with no scope held, from the frames 116a2d3 <- 116a03b <- 1165f99 <- 74c827 <- 745cb3
<- 3d4a57 <- 3d4d0f (BuildCache). Every post with listeners waiting whose call stack holds a BuildCache frame is held
now as well (the seventh held count). The posts both clients serve came from the event delivery (SequenceControlUnit,
0x1169f16) and the docking bay update (0x1165481 <- 0x74c37a <- 0x53f535); no shared post had a BuildCache frame.
native_gate_anim_listeners = 'scopes' keeps the scopes rule only.

Each client's served posts are counted and digested in the status row (21 Nov): served=N digest=D, D a running FNV-1a
of (tick, state, scope, number of waiting listeners, each listener's class as a vtable RVA), all portable. Two clients'
per-tick rows part at the first one-sided post. Every served post is also an ANIM_SERVED_ROW (ring of 4096): its tick,
state, the owner component's portable key (the runtime ID at [[controller+8]+0x58], resolved by the handle function
0xcd480), scope, the listeners' count and first four classes, and the first eight X4 return addresses (RVAs).

## The anim watch (26 Nov)

A diagnostic: every set-state of an animation whose owner is a watched object or lies under one (up to six parents)
becomes an ANIM_SET_ROW with tick, owner key, state, scope (7 under a cache build, 0 the simulation's) and eight return
addresses. It was made for an observe battle in which a destroyer turret's launch frame differed at rest and its
target was picked on one client only. Nothing is changed by it.

## Shared with the anim clock (27 Nov)

anim_clock asks animl_local_context whether a sequence with waiting listeners is sampled by what a client draws: the
render pass, a camera event, or a cache build on the stack. A player's own code is not held there: a presentation
scope runs player k's view and interactions as player 1's run unscoped on client 1. In a rooms test, player 2's
transporter click in its presentation scope opened no menu while the clock held that scope. The UI's Move, a view
call and the dispatch of a presentation ID also carry a player's actions.

The cache-build test uses the scope flags' quick answer first (scope_flags SCF_Q_CACHE) and walks the stack only when
it cannot tell; native_gate_unwind_compare counts where the gate's own unwinder and RtlCaptureStackBackTrace disagree.
