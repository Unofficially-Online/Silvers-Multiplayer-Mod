# Join: history

What was found while building the hot join, and why the code is the way it is. The module: `session/join/join.h` and
its parts (`src/native/engine/lockstep_join.h` before the move); the world side table is `session/join/join_world.h`.
Oldest first. Offsets and RVAs are X4 9.00's.

## Why a side table (1 Nov)

X4's loader does not rebuild the world that saved. `AIDirector_Import` draws every blocked AI wait's duration again
(see `ai_wait_rng`), and `Cue_ResumeAfterLoad 0x1115960` schedules every waiting cue again from the loading clock:
state 1 (condition checks) at max(now + 1 ms, min(activation, now + check interval)), state 2 (pending delay) at
activation plus a delay drawn again (see `md_resume_rng`). The two keyed load modules make two loaders agree with each
other, not a loader with a session that has run since. So the running clients write what the loader drops, at the same
step boundary as the save, and the joiner puts it back right after its load.

## AI timed wakes (1 Nov)

The AI director (`*0x6cf15f0`) keeps its timed wakes in an intrusive red-black tree at `+0x1c0`: the header with root
`+0x8`, free list `+0x10`, leftmost `+0x20`, size `+0x28`; a node with parent `+0`, left `+8`, right `+0x10`, colour
`+0x18`, key (a double) `+0x20`, context `+0x28`. Equal keys insert to the right, so ties keep insertion order.
`+0x200` and `+0x218` are two wake vectors {begin, end, capacity}; `+0x230` is the index `RequestWake 0x106f910` appends
to. `Move 0x106d250` toggles the index each pass and drains the other vector until a pass finds nothing, so after Move
both are empty and only wakes requested later in the frame wait there. Move wakes every node whose key is at most the
thread's game time, in tree order.

Every AIScriptContext is on the global intrusive list `AI::g_AIScriptContextList`: head `0x6cf2808`, tail `0x6cf2de0`,
next `+0xb8`, prev `+0xb0`; the constructor `0x10631b0` appends and the destructor `0x1063410` unlinks. The director's
`+0x148` is not that list: it is a short vector of contexts that the import and the script refresh flag
(`AIDirector_RemoveContext 0x106f710` drops a finished one), normally empty. The first capture read it and found no
context while the tree held 17,904 nodes.

A context: `+0x120` entity, `+0xd8` script (its `+0x58` the version), `+0x188` wake mask, `+0x18c` reason, `+0x190` due
(-1 none), `+0x1a8` its tree node (the header when none), `+0x1b0` and `+0x1b8` its index in vector 0 and 1 (-1 none).
The capture takes every node in tree order, both vectors in order and the key of every context on the list. The joiner
empties its tree through the engine's own erase `0xb4b810` and refills it in the captured order through the insert
`0x10c85d0` that SetTimedWake calls, contexts found by key; the vectors are rewritten in place.

## The MD scheduler and cue keys (1 Nov)

`*(0x6cf1828)+0x40..+0x48` is a binary min-heap of 24-byte entries {double time, uint32 seq, uint32 kind 1..5, Cue*},
ordered by (time, seq); seq comes from the global counter `0x38f52a4` (`MDScheduler_Schedule 0x1122ae0`). A cancelled
entry has no cue. Pop order depends only on (time, seq). The joiner gives each of its entries the session's time and
seq back and sorts the array (a sorted array is a valid heap), then sets the counter.

MD::Cue (vtable `0x2c75170`; `Cue_CreateInstance 0x1111a40`, the static constructors, the MD import `0x11121d0`):
`+0x150` its MD script (a static cue; 0 in an instance), `+0x158` its parent, `+0x160` its static cue (a static cue:
itself), `+0x168` a root instance's creator, `+0x170` its root instance, `+0x180` state, `+0x190` its sub-cues by
static slot (an instance mirrors its static cue's: `0x111dbb0`), `+0x1a8` the root instances it created
(`Cue_CheckConditions 0x111c290` appends; `Cue_Destroy 0x1113900` moves the last one into a removed one's place; the
save `0x111a260` writes them in order and the import rebuilds them in that order), `+0x1c0` a static cue's every live
instance (creation or load order: not portable), `+0x1f8` the activation time. A nested instance is in no `+0x1a8`
list: the first key, which looked every instance up in its static cue's `+0x1a8`, refused at the first heap entry.

The keys. A context: (owner class, owner portable ID, FNV-1a of the script name, script version). A cue: (name, root,
ordinal). The name is the static cue's path key, FNV-1a of `<script>.<root>.<...>.<cue>`: the script's name and the
own name (`+0xc8`) of every static cue from its root (parent 0) down to it. A nameless one below the root, which the
loader does not make, is `#<slot>` in its parent's sub-cue slots. The loader refuses unnamed and duplicate cues, so
roots and siblings have distinct names and the path names every static cue. A static cue has root 0 and ordinal 0.
The root of an instance is the key of its root instance R (`+0x170`): the key of R's creator C (`+0x168`; a static C
by its path key, an instance C by its own cue key) mixed with R's index among the non-empty entries of C's `+0x1a8`.
The ordinal is 0 for R and otherwise a hash of the sub-cue slots (`+0x190`) from R down to the instance through the
parents (`+0x158`). Within one root's tree a static cue has at most one instance, so (name, root, ordinal) names every
cue. Keys that repeat with different values are ambiguous: strict mode refuses them, report mode counts them.

## The static cue path, not the name map (1 Nov)

A static cue's own name is the std::string at `+0xc8` (the XML constructor `0x1111170`, the MD import, a library
user's sub-cue copy `0x1111dd0`, the import's second pass `0x1118d70`); every static cue of a script has that script
at `+0x150`, whose name is the std::string at `+0x18`. The script's name map (`+0x60`) is not a usable key: walking it
in key order with a budget of 8,192 steps reached about 2,700 entries, and the large story scripts hold 2,900 to 4,400
(named cues and libraries plus one entry per library user's sub-cue copy). Every cue named past the budget read as
unnamed, and a join refused at heap entry 179 on a static cue four levels below a root. The key walks the cue's own
fields instead; that path is now every module's cue name too (`determinism/scripts/md/cue_name.h`).

## Pairing without the activation (1 Nov)

The save writes a cue's time with six significant digits, so a loaded activation is the session's rounded: in one
test exactly the 243 heap entries whose activation survives that rounding paired and 11,987 did not. The joiner now
pairs by (name, root, ordinal, kind, state), gives a paired cue the session's activation back and counts one further
off than the save's rounding as far (strict refuses it). Unpaired entries are classified by the first key part that has
no counterpart and sampled with every key part, both sides, for the logs.

## Refusals that name their record (1 Nov)

An early refusal said only `tables:md:22:0/17904/0/0`; another said only `tables`. A refusal now names the capture
part, the site and the progress, then the record that failed: the check and the raw fields it read.

## Identities, gate state and the package (1 Nov)

A save writes runtime IDs and the loader maps them to new ones. The running clients write the portable key (a saved ID
of the boot snapshot or a created ID, `determinism/creation/world_identity.h`) of every runtime ID; the joiner's import
observer records the session's portable key for each imported object instead of the save's ID, so every keyed module
draws as on the session. The gate state travels too: the session tick T (the joiner counts session ticks from T, its
`stats.issued` is T at the admission), the game and real clock bits (restored when the loaded clock differs by under
1 ms) and the runtime ID allocator's next ID (in `native_gate_runtime_ids` set mode the joiner's head skips to it).

The package (`<save folder>/mpjoin/j<T>.x4join`; the format is `tools/dev/native_gate_join.py`'s) is a header, the
sections GATE, IDS, WAKE, WAKEVEC, MDHEAP, MODULES (the join status of every armed module), CTX, LUA and, from version
2 on, the world side table, each with its SHA-256, and a SHA-256 trailer. The portable digest (the client-independent
lines of CTX, WAKE, WAKEVEC and MDHEAP without seq, the fixture views, one line per world section) goes into the SAVED
record: every saver must announce the same one.

The joiner's `gate.join_load(package, sha, mode)` runs before LoadGame: it verifies every hash and arms the import
mapping. At the admission (boot phase 3) the joiner restores clocks, tree, vectors, heap, counter, allocator head and
the world side table, compares the context keys and sets the tick base. Strict mode, the default, stops with
JOIN_STOP_REASON on any difference; report mode applies what matches and reports every difference. Until the handover
tick the joining slot's blob in a permit is the relay's stand-in, not the joiner's own proposal, so `join_own` skips
that comparison for those sources. The snapshot fixture's twelve actors must be saved identities of the package, else
nothing binds them, and the session must be past tick 4, when every client has enrolled them.

The first version did not cover attention levels and nav deadlines taken from the loading frames, a flying ship's
navigation state, the Gravidar round-robin cursors, the listener order of event-driven cues and the loaded objects'
runtime IDs. Later package versions and the sibling modules (`join_ids.h` and others) carry most of them; MODULES
says which modules are carried.

## The join save at the boundary (1 Nov)

The gate's frame hook after step T calls `GameClass::Save 0x9f0dd0` (game `0x3d196f0`, file, name, online 0) as its
only caller `U::UniverseFrameUpdate` does at `0x9fe7ca`, with the MoveWorker's thread clock, view selector and RNG word
copied in for the call. The file lands in the save folder's subfolder `mpjoin`, which the game's save list does not
show. No engine save may be pending (countdown `0x3d198a8`); the one-time "game modified" byte `0x31c20c7` is cleared.
Every present client saves at T, so the save's own side effects (released cues, pathing results) happen on every
client alike. A failed save never stops the session: the client announces FAILED and the relay refuses the join.

The session's view of each snapshot fixture actor at T rides the GATE record, so that a joiner binds what the
session's gate bound (one test's actor was a wreck with its drift controller).

## Pins: X4's code as shipped and as it runs (1 to 2 Nov, 2 Dec)

The session's own modules patch inside several pinned functions (the AI module's call at `0x106e3f6`, the MD script
RNG's at `0x112208b`, the MD resume RNG's at `0x1115bad`), so the live bytes are not the pins at the save tick: a live
test refused both savers with `pins`. Two checks instead. The file check reads each range from the executable file and
hashes it against its pin, once per process (the arming and the load warm it on the UI thread). The live check, at the
save and at the admission, accepts a byte that differs from the file only inside one of this gate's hooks: a call or
jump with a 32-bit displacement (E8, E9; FF15, FF25 through a pointer) into this gate's memory.

Data patches of ours are accepted too while their module says they are installed: the travel snapshot rewrites a
displacement byte inside the Agent update, and a join refused on it once that function was pinned. Bytes our modules
changed before the arming (about 30 ticks before T) are kept: a join refused on an exact-reciprocal rewrite. The joiner
has no arming, so its baseline is taken at the admission, right before the check: on a joiner only the file check
binds. Since the 2 Dec hotfix the file's ranges are read at the running build's RVAs and hashed against that build's
pins.

## The world side table, versions 2 to 13 (2 Nov to 5 Dec)

Each version added what a census at T+1 showed apart. Version 2: HEALTH and POSE (what the save rounds or omits in the
census health and motion domains). 3: SHIELD, NAV, ATTN, KEYS (shield groups' other fields, flying ships' navigation
state, every object's attention level and due, the gate's first-call key tables). 4: PATH, REGION (the pathing
manager's agent batches, the hazard regions' damage field timers). 5: FLIGHT, SPLINE (every navigation Agent's flight
control model and its leg spline). 6: AGENT (the Agent inputs the linear step reads). 7: ROUTE (waypoint entries;
256 per vector since 7 Nov: a late join's ship on a highway route held 68, so its route went out uncarried and it
re-planned at T+2). 8: PARAM, DOCK. 9: STEER, STEERPT. 10: SOLVER (the Agents' motion solvers, in no save; the
constructor leaves 24,126 bytes unset, so only which Agents hold one enters the portable digest) and BULLET (a census;
bullets are in no zone's children vector). 11: GRAV, GRAVC, GRAVS (the radar: the save writes every unit as an empty
`<gravidar/>`, so a loaded unit's first scans post events the session never posts). 12: SPLM and its parts (the save
writes spline models empty, so a joiner's model brakes), GRAVN, GRAVP, GRAVQ. 13 (3 Nov on, sections 36 to 102):
everything later, below. A strict joiner refuses an older package; a report joiner admits it.

Version 13's sections, each for something the load leaves other than the session holds it:

- JOBE: the job engine's schedule (its update runs 5 s after its last run; a load runs a full pass at once).
- EVQT: the events waiting in their sources. A load schedules its own: in one test 9,838 of 10,011 engine parameter
  events were up to 8 s apart. EVQT stays out of the portable digest: two savers' pending events differ (each client's
  own player objects). Since 4 Dec it also names each NPC created event's NPC, because every such event comes from the
  universe's one event source and the source alone cannot tell them apart.
- GRAVD, VIEWK, VIEWF, VIEWP, GRAVB, VIEWL, PEND, LIVEF, SPEC: the component view cache the radar reads. The session
  republishes a low-attention object rarely; the joiner's load publishes every view live, so its radar gained or lost
  contacts. VIEWF went through many forms; the rule that held: the joiner keeps its own words on every component the
  session had in flight and on all its ancestors, and writes the session's everywhere else (most components sit at
  attention 1 with stale poses). SPEC: AddCacheSpecification starts an entry at a random phase.
- SHOOT: the weapons' shoot controllers. The line-of-fire check runs at most once a second; the session's last check
  was clear, the joiner's check at its load came out blocked, so it held fire 27 ticks. A controller made at the load
  also holds a slightly wider aim cone than one made at the session's boot.
- ATTK: the attack throttle times, which the save keeps to four decimals.
- NAVC: a navigation controller's cached transform and velocity, which the load overwrites with the save's pose.
- JOBS: compared only. Writing a job state word changed nothing in the census and the job ships were still built in
  another order; its meaning is not known.
- GONE: the session's census rows of objects gone at T (8 Nov: every saved row). A joiner's rows come from the save,
  which holds the living only: 2,360 rows were only on the session at T+1. The save can also leave out an object still
  in the map at T (a character gone at T+1), so saved rows travel whether their object is gone or not.
- BODY, BUPD, LDC, NAVT, NMESH, NOCT, AGTT, AGCB, PBNK, IKV, RCNT, ECOS, SHPW, TRDN, NPCA, JOBG, CODE, ENGR, SHGR, BNDS,
  OMGS, RESV, PCSV, CONN, WARP, ARES, LSTN, UNDK, SRCS, FOBJ, CUEI, ANIS, ANIL, ZREF, SREF, PMOD, NEED, ACCT, KIDS,
  DOOR, DRON, REFP, SPWN, DKEY, DEFR, BCLK, HWCF: see `docs/native/history/join_world.md`. The record layouts are
  declared in `join/records.h` and `join/records_v13.h`.
- TURT (5 Dec): every weapon's next weapon-mode update time (+0x360): the save keeps none, so a joiner's turrets fell
  due on other ticks.
- SMOV (5 Dec): a drifting wreck's parts' static controllers: the load left a wreck's engine without one, one object
  apart at T+1 and the nav mesh apart from T+28.
- BAYF (5 Dec): a docking bay's flag +0x36c, which a load sets to 1.

The package reader's seen-section mask became 128 bits wide on 5 Nov, when the section kinds passed 64.

## The joiner's unmatched MD entries (2 Nov)

In report mode the joiner's heap entries without a session counterpart are dropped. Four were cues X4 instantiates on
every load (a signal leak manager, two Patch_Userdata cues, a timelines unlock message): the session ran them at its own
load long before T, and left on the heap they ran at T+1 on the joiner alone.

## JobEngine::Init without its spawns (3 Nov)

A joiner's job ships come from `JobEngine::Init 0xf0b340`, which the module update calls at `0x9eb8cb` on the MoveWorker
after `GameClass::Load` and after the loading mode ends. Init runs its job pass with the initial flag on for every job
of its filter, and the job update `0xf03e40` then spawns what is missing now. Holding all of Init kept the joiner free
of its own job ships, but without Init's bookkeeping its first pass spawned 926 objects the session never had. So the
call goes through our thunk with an empty filter, and the jobs whose own flag (`+0x469`) makes them spawn in Init's
loop anyway get that flag cleared for the call and set back after it. The regular passes then spawn as the session's do.
The older "hold the job engine in every boot frame" path stays in the code, off.

## The joiner's boot event passes (3 Nov)

A load delivers the events due at its time before the first gated tick: `EventSystem_ProcessDueEvents 0x99bb50` from
`GameClass::Load` at `0x9f0a43` and from the frame update at `0x9fdf86`. The session delivers those events in its pass
of T+1; the joiner's boot passes delivered them before the admission, whose AI and MD state then overwrote what their
handlers did. Holding both passes whole removed that, but then the load's own events (4,096 NPC created, 6,748 joined
formation, 11,899 Gravidar access updates) reached the admitted MD at T+1. So the hold is by class: the classes the
session had due at T. Each such due event is swapped in its source's tree for a stand-in whose type nobody listens to,
and kept; after the admission the kept events are posted again at their times.

Holding all events (5 Dec, `native_gate_join_hold_all_events` with the session filter): a docking bay's load posted
an open-fence animation event due at the load's time. Where its class was held, because the session had others of it
due, the repost opened the fence at T+1; where it was not, the boot pass opened it before the admission. Either way
the bay's fence listener asked for a nav mesh rebuild at T+27 that the session never asked for. So the hold keeps the
due events of every class, and the session filter gives back only what the session had due.

## Wake masks at the admission (3 Nov)

A context keeps its wake mask set until Move runs it and asks for no second place in a vector while it is set. Two
pilots' contexts queued in the joiner's boot lost their place when the vectors were emptied but kept their masks, so a
wake at T+1 never queued them again and they never ran. The admission now clears every mask and gives the session's
queued contexts theirs back.

## The construction ID counter and the job generator words (4 to 5 Nov)

X4's construction ID counter (`0x38f4dd0` under the lock `0x3d6b940`) had drawn five more on the joiner's load; the
session's value at T rides the GATE record. The job generator word (`*(job+0x528)`, which the ship generator draws its
macro choice from) is seeded at import and advanced by every spawn; the save does not hold it, so a joiner's job spawned
other ship macros four draws behind the session's (JOBG).

## Hooks for other layers at the admission (4 Nov)

A layer that rebuilds objects the save holds in another form (the pilot layer's loaded PlayerController) runs right
before the runtime ID skip, while the joiner's load list still takes every shared allocation. The pass layer (region
camera, mass traffic, travel snapshot) runs the joiner's synced pass of T once the tick base is T, so that T+1 starts
from the passes of T as the session's does: without it, those three were apart at T+1 only.

## Fixture flight generations (4 Nov)

The session's eleven live fixture actors had steering samples seeded once, the joiner's none, because it registers the
loaded model already seeded. The generations ride the GATE record.

## Created census rows at T (7 Nov)

A created object whose census row the session holds travels with a flag in IDS, so a joiner takes the row at its first
capture even when the object is gone by then (four such rows at one capture).

## Path orders (7 Nov, 26 Nov)

`g_PathingManager +0xb8` is a list of queued Path orders that the frame dispatch swaps out under a lock and runs: a
std::list of {`+0x10` a key, `+0x18` a Path order} with a sentinel head and its size at `+0xc0`, swapped under the lock
`+0x90`; each order's slot 1 runs with the Agent its key names (the map `+0x130`), then slot 0 destroys it. A
one-shot breakpoint after the admission showed the joiner's first flight model change came from such an order at T+1:
the load had queued orders the session's frame T ran long before. The joiner drops them at its admission. On 26 Nov the
saver side followed: orders that step T queued after the frame's dispatch run at T+1 and are in no save, so the join
save is declined as busy while the list holds any and the relay asks again a few ticks later (an abort order there set
an Agent's re-plan flag on the session only, and the pathing banks parted at T+5).

## Shape refresh and shape hold (6 to 11 Nov, 5 Dec)

A body's compound holds its parts' poses as of its last shape refresh (`XPhys::Body_UpdateShape 0xbff80`), due per
shape holder. The session's due times ran on from long before T; the joiner's started at its load. A bullet met a
fixture ship's moving part 0.83 units apart on the two. With the shape refresh every client forgets its fixture holders
after T+1, so every holder refreshes at T+2 from the same poses with the keyed draw. On 10 Nov this covered every body:
a ship rebuilt inside its old wreck was moved out at its next refresh, 255 ticks later on the joiner. Every zone's mass
traffic is made anew in the same step, since its members are in no save.

Bullets are cast in the Move passes before the scene step refreshes any compound, so the casts of T+1 still saw the
session's compounds up to five seconds old and the joiner's as its load built them: a bullet missed a ship on the
session and hit it on the joiner. The shape hold (11 Nov): the session forgets the holders after T-1 so the scene step
of T refreshes every body from the poses of T; after T every holder's due goes one and a half ticks past T; the joiner
refreshes every body at its admission with the thread time at T's. A real run joined with no digest mismatch where every
run before parted at T+1. On 5 Dec a playing joiner learned to hold the shapes of a later join's T as well.

## The admission's other carries (9 Nov)

- MD muted for the load's NPC created events (a join default): a load raises one for every loaded NPC and MD heard
  them at once, past the boot hold, starting a state machine early. The game's own script notes that the event is not
  meant for NPCs a load creates. On 4 Dec the repost learned to keep only the NPC created events the session had due at
  T, by their NPC: the class hold had posted again all of the load's, and the joiner's MD started a machine for an NPC
  the session's did not.
- Boot hold by session due (a join default): only the kept events whose source and class the session had due go back.
- Cue ordinals (CUEI): the cue save writer does not write a cue's runtime ID. It looks the cue up in the script value
  table `0x31be0c0` and writes that ordinal. The table is empty after the save: Save builds it and `0xcbdc30` clears it
  at the save's end (its only two callers), so the capture runs at that function's entry through a one-shot int3, armed
  for the join save alone.
- Hold fire and hold bullets: a joiner's weapons make no shot and its bullets do not move between the load and the
  admission. A shot of the loading frames is one the session never made.
- The kept events' reference: `PostEvent 0x99a3f0` stores the source's handle at event `+0x10` and takes a reference.
  A kept event posted again left the load's reference for good, so a killed source was never deleted (three computers
  of a corvette: two references against one, alive at the end). The repost now gives that reference back. The handle
  is the source's control block (slot `0x11a8`: the component's `+0x38`, count `+8`, state `+0xc`); in state 3 the
  source is being destroyed, PostEvent deletes the event instead and its destructor gives the reference back.

## The package off the frame (23 Nov)

A late join's 192 MB package held every client about 3.3 s after the save and the capture (write and hash about 1.9 s,
build 1.4 s). A worker thread now builds, writes and hashes it; the step boundary takes its result. Two partings seen
while moving it belonged to the join tick, not to the worker.

## The raw join save (4 to 5 Dec)

X4 compresses its save on one thread the step waits for. The join save is now written raw and the writer thread gzips
it (2.07 s save, 3.4 s gzip off the step, 33.9 MB); X4 at deflate level 1 took 2.81 s for 48.3 MB. The file's hash uses
BCrypt's SHA-256 (about 0.2 s for 343 MB): the portable routine held the step 4.2 to 5.3 s on a second test PC, longer
than the compression it saved. Deleting the 359 MB raw file took 62 s there (the virus scanner reads it first); with the
delete before the package, SAVED came 90 s after T and the relay refused the join, so a thread of its own deletes it at
the lowest priority. The deflate level rewrite stays as an option and serves the periodic saves: X4 writes a save
through zlib's gz layer, whose `gz_init 0x12d2cc0` is `deflateInit2_`'s only caller and asks for the default level.
`deflateInit2_` picks it by `cmp edx,-1; mov esi,6; cmovne esi,edx` (`0x12d52b6`, 11 bytes); for one save call those
bytes are `mov esi,L` and a 6-byte nop, and they are back right after it, since the gz stream is opened, written and
closed inside the call. The file is a standard .xml.gz either way.

## The unpaused clock (6 Nov)

NPC speech lines end on X4's unpaused clock. With the speech clock module every session client sets it to one value at
its first gated frame and adds each frame's step, so at T all hold the same double; a joiner's own boot left another
value, and the module would set the start again or refuse. The saver's value rides the GATE record and the admission
writes it and marks the speech clock set.

## Diagnostics for one investigation each (3 to 8 Nov)

- AI watch rows: the watched owners' AI contexts at T, T+1, T+2. They found the lost wake masks above.
- Job watch, job raw, job dump, job queue and job count rows, and the object code counter's changes before them: a job
  built a different waiting ship on the joiner, and later the joiner's jobs spawned fewer ships in another order. They
  led to JOBS (compare only), JOBG and CODE.
- The transform publication watch at five PropagateCacheFlags call sites (one crosses a 64-byte line and stays native).
  It served VIEWF, LIVEF and SPEC.
- The one-shot breakpoint after the admission (an int3 at a chosen RVA, the first caller kept): it found the Path
  orders. A second thread of a parallel pass can hit the same int3 before the byte is back; it resumes (8 Nov).

## SETA, the census at T+1, absent slots, the missions table (3 to 6 Dec)

A joiner starts at normal speed, so the session declines the save while SETA is not at rest. The census at T+1 is read
whole on saver and joiner (5 Dec). The session's absent-slot state and its missions-per-player table are restored
natively at the admission: the probe restores its Lua lines only after T+1 was issued, and a second joiner stopped in
its first step on a slot that was still absent there; the probe's later restore writes the same values.

## Appendix: the package's records in detail

What each record of the world side table holds, as the capture reads it (`session/join/join_world.h` captures and
admits them; the record types are in `join/records.h` and `join/records_v13.h`; the byte format is
`tools/dev/native_gate_join.py`'s). Offsets are X4 9.00's.

- SHIELD (v3): a destructible's shield group's other census fields (delay `+0x48`, rate `+0x28`, factor `+0x50`, the
  modifiers' three factors and whether it has them `+0xa0`): the census hashes them with value and changed time.
- NAV (v3): a navigation controller's refresh time `+0xc0` and its cursor `+0xc8` as the census reads it (relation to
  the read selector `0x38f4ee4`: 0 the read bank, 1 the write bank, 2 none), the parameter due `+0xd0` and enable
  `+0xd8`, the obstacle probe's due and enable, and both pathing state banks by role (0 the bank the read selector
  names, 1 the other): six vectors' x, y, z lanes, two references and the pending entry as portable IDs, the
  transition count, mode `+0xcc`, eta `+0x150`, arrived and notified `+0x159`, `+0x15a`, layer `+0x15b`.
- ATTN (v3): every present object's attention level `+0x1ec` and, for an Object, the attention timer's due `+0x2e0`.
- KEYS (v3): the gate's insert-only first-call tables, so that the joiner's first admitted call is no first call where
  the session's was not: 1 attention_all, 2 the nav probe init, 3 the nav parameter init, 4 and 5 the fixture actors'
  attention and navigation first refresh.
- PATH (v4): the pathing manager as its next pass will find it at T+1, sorted by (kind, vector, batch, position): kind 0
  one record per batch vector (its number of batches, AssignAgentToBatch's round-robin index); kind 1 one per batch (its
  member count, its cursor's index in list order, its flag byte: its first 100 agents always get a full update); kind 2
  one per member in list order, by its Agent's owner; kind 3 one per Agent on the new-agent list.
- REGION (v4): every hazard region's damage field: the field's index in the region's vector, its last and next pass
  times (`determinism/random/region_rng.h`).
- FLIGHT (v5): every navigation Agent's flight control model (`Agent +0xf10`). A linear model carries what its step
  integrates from: the target state, the leg (flags, start position and time, the time of the last step, from which the
  step's dt comes unless it is -1, progress, the new-leg flag, speeds, length, the leg's basis), the leg spline's scale,
  length, minimum and maximum, and its flags. Another model is carried by kind only.
- SPLINE (v5): the linear models' spline vectors: one record per Bezier segment, the parameter pairs 20 per record.
- AGENT (v6): one record per FLIGHT record: the Agent's accelerations, angular rates, speed limits, throttle rates,
  arrival distance, formation speed, turn rates and pending factor, its mode and re-target bytes, the lengths of its
  waypoint vectors and of the member vector of the group it leads, and whether it follows a formation.
- ROUTE (v7): per AGENT record a head (the linear model's SetState word, the Agent's four route references, the two
  lengths and the route bytes), then the waypoint and pending waypoint entries (`U::Path::FlightPoint`, 0x90 bytes),
  each with its reference and its sub-point's as portable IDs. A connection pointer is not carried.
- PARAM (v8): the Agent's three flight parameter slots by role: the read slot, the write slot and the Agent's own copy
  `+0x340`, which the linear step and the Agent update read. The Agent update's scratch inside a slot is not carried.
- DOCK (v8): every dock and undock movement controller: its start time, animation selector, option bytes and the x, y,
  z lanes of its vectors, what the census hashes of it (`determinism/flight/dock.h`).
- STEER (v9): every steering flight control model: its state ranges, its target IDs as portable IDs, its active and
  default behaviours with their carried bytes, the length of its path vector (the points in STEERPT) and of its
  avoidance cache (a copy of the obstacle publisher's list, count only), and whether an async path job was pending.
- SOLVER (v10): every navigation Agent's motion solver (`Agent +0xf80`, in no save; allocated at the Agent's first
  steering or spline step), with every qword that points into the object as its offset and every one into the image as
  its RVA. A linear model's Agent keeps a dormant solver of an earlier fight; at most a few hundred of them travel.
- BULLET (v10): a census of the projectiles in flight at T, from the component registry (bullets are in no zone's
  children vector), by zone and registry slot, with the shooter, the movement controller and the macro. The joiner
  writes nothing.
- GRAV (v11): every Gravidar unit of the table whose owner has a portable ID: its kind, the four contact lists' lengths
  and its bytes. The joiner writes the radar group's object, the view states and, for an active unit, the times (last
  scan, next due, last has-scanned post, flags).
- GRAVC (v11): the contacts in the session's order, by portable ID. A unit keeps a destroyed contact until its next
  scan, about every 50 ticks, whose apply counts it as removed and posts a has-scanned event. A joiner that left it out
  posted nothing, so its 10 s timer post ran ahead of the session's and the units' has-scanned handlers ran 71 ticks
  early. With `native_gate_join_grav_dead` the joiner writes the dead contact's runtime ID into the list when it is no
  component of its own either (runtime IDs are allocated alike).
- GRAVS (v11): the worker's pending and current sources, every field sector's factor-pass deadline (seen once
  `native_gate_gravidar_deadlines` admitted its first Move) and the Gravidar thread's round-robin sector cursor as
  `native_gate_ai_schedule` expects it at T+1; a cursor of 0 scanned other sector windows than the session's.
- SPLM, SPLME, SPLMSEG (v12): a spline model flies a route of two deques of entries, each owning a heap spline, two
  embedded splines and a request deque the pathing calculator answers. The save keeps none of it, so a joiner's model
  has no route and brakes (two scouts lost 1.4 % of their speed at T+1, a fixture actor stopped). One record per model,
  per deque entry with its spline, and the splines' segments and pairs.
- GRAVN (v12): each sector's zone groups and their neighbour lists, which the Gravidar fills when a zone is added; a
  scan pairs a group's units only with its neighbours'. The session's lists grew zone by zone, the joiner's were built
  at its load, so a 40 km radar found contacts at 26 to 39 km on the joiner only.
- GRAVP (v12): the published view cache poses the radar reads off the MoveWorker. An object out of sector republishes
  rarely, so the session's poses are those of their last publication and the joiner's those of its load. For every
  Gravidar unit's owner and its ancestors below the sector, both views.
- GRAVQ (v12): the Gravidar worker's private command list at T: the pass of T posted its has-scanned events there and
  the publish of T+1 splices them into the event command queue.
- JOBE (v13): the job engine's last run and its round-robin cursor (a job ID); its update runs 5 s after its last run.
- EVQT (v13): every event waiting in its source at T, by source, class, type, place and time. A source without a
  portable ID (a sector) goes by its runtime ID. Since 4 Dec a second record of an NPC created event names its NPC.
- GRAVD (v13): every ship's cached parent in both views: the radar's gather drops ships whose cached parent is an
  internal dock, and a joiner added two docked ships at T+1 that the session's scan left out.
- VIEWK, VIEWKC (v13): on the session a docking bay whose ship was built in it after the start keeps its "children
  changed" view flag pending and its published children empty, so its station's radar never sees the ship; the
  joiner's load publishes every view. The joiner writes the flags and, where the session's children are among its own,
  the children in the session's order; it never adds a pointer the view did not hold.
- VIEWP (v13): the settled published pose of every component whose cached parent is a zone, beyond GRAVP's owners.
- SHOOT (v13): every weapon's shoot controller and shot state. The weapon's request check casts a line of fire at most
  once a second and fires only while it is clear; the session's last check was clear, the joiner's check at its load
  came out blocked, so it held fire for 27 ticks. The aim cone (`tol`) of a controller made at a load is five units in
  the last place wider than one made at the boot, and one weapon fired on the joiner only.
- ATTK (v13): an attacked event passes only for another attacker, another method or a second after the last attack;
  the save keeps those times to four decimals, and one attack passed on the session and was throttled on the joiner.
- LIVEF (v13): the transform publication's static bit, set at an object's setup and kept until the next. The session
  keeps the bit of the object's setup, the joiner's load computes it afresh, and an object with the bit clear keeps
  republishing its transform.
- SPEC (v13): AddCacheSpecification starts an entry with an interval at a random phase, so the joiner's load builds its
  view cache entries at other phases; the joiner writes the session's entry into its own of the same kind.
- NAVC (v13): a navigation controller's cached transform and velocity, which GetTransformImpl returns when the state
  is not relative to the parent; the load writes the save's absolute pose into it.
- JOBS (v13): per job, the state's word `+0x48`, compared only; a job is keyed by the FNV-1a hash of its ID.
- CUEI (v13): the cue save writer looks a cue up in the script value table (`0x31be0c0`, a tree of {type, pointer,
  ordinal}) and writes that ordinal, not the runtime ID; a joiner places each loaded cue at the runtime ID its ordinal
  maps to (`session/join/join_ids.h`).
- TURT (v13): a weapon's next weapon-mode update time: the ship's update returns while it lies ahead and else sets it
  to now + 1 + a draw of the thread's word.
- SMOV (v13): a load left a laser tower wreck's engine without the static controller the session's had, one object
  apart at T+1 and the nav mesh apart from T+28.
- BAYF (v13): a docking bay's flag `+0x36c`, which the undock queue's serve asks for; a load leaves every bay at 1.

removed by cut group 6a (hot-join closed rows)
