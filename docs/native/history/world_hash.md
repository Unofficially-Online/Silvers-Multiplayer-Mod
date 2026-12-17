# World census: history

What the census reads, what was found with it, and why each rule is there. The module:
`src/native/engine/session/world_hash.h` (with `session/world_nav.h`). Oldest first.

## The first census (27-29 Oct 2026)

A read-only, same-tick census of the imported UniverseIDs: each object and domain gets a SHA-256, and the sorted
object hashes form one root per domain (topology, health, motion, timing). It deliberately claimed no coverage of new
objects, arbitrary controllers, AI, cargo or MD at first. Fields it cannot read are reported, never hashed as raw
pointers: an unknown class, an unknown movement controller and a reference without a saved ID each set a flag and a
count.

The class of an object comes from its vtable's IsRealClass slot (`+0x11e0`, slot 572). Every pure IsRealClass stub
shares one 36-byte body whose rel32 points at a class bitmap of two bits per class ID, so the census decodes the bitmap
instead of calling any engine getter. The classes it uses: destructible 36 (hull at `+0x280` and the shields),
positional 77 (the movement controller at `+0x200`), object 73 (`0x49`).

The pathing banks: the census records X4's read and write bank selectors (`0x38f4ee4`, `0x2f4b6f4`) before and after
each capture and refuses a capture in which they changed, without touching either selector or any controller cursor.

The census reads through a guarded copy (`sample_read`). A capture reads each of about 522,000 objects some ten times
(navigation objects some 75), and a ReadProcessMemory call each made a capture take about 3.5 s.

## Schema 2: the navigation fields (28-29 Oct 2026)

The enriched census (`WORLD_IMPORTED_2`) folds the navigation part of every object with a NavigationController
(`session/world_nav.h`) into its motion and timing roots. Its layout is pinned in ten X4 functions; the travel snapshot
rewrites one displacement byte inside the agent's update, so that pin hashes the native layout with the original byte
put back. Two of the pinned ranges start eight bytes in, because the transition and creation hooks own the first eight.

## Created objects (29 Oct 2026)

Objects created after the snapshot load get portable created identities. Their rows follow every saved row (key bit
63 set), and references resolve to them.

## Shields as the lazy getter leaves them (30 Oct 2026)

`native_gate_world_hash_shields = 'canonical'` hashes the shields in the form X4's lazy getter leaves them, at the
thread's game time (TLS block `+0x300`).

## Health rows (1 Nov 2026)

The census hashes hull and shields only every stride ticks. In a Windows against Linux comparison one object's health
differed at tick 570 and not at 540, and the 30 ticks between were unseen. `native_gate_world_health_ticks` writes a
WORLD_HEALTH row per watched object at every tick in a window, read as the capture reads it; nothing native is called
but the find, nothing is written. tools/dev/census_world_health.py compares two clients' rows.

The motion watch (zone membership) and the hybrid sectors' census split came the same day as read-only observers of
each item.

## A joiner's rows (4-17 Nov 2026)

A hot joiner's rows come from the join save, which holds the living objects only. The session also keeps rows for the
snapshot's and created objects gone since, and for objects the save left out. The package carries them (GONE, section
49, from 8 Nov every saved row of the session): each becomes a row with runtime 0, read absent. A row the joiner has
itself stays its own.

A joiner also takes the rows of the created objects the session's census held at T (7 Nov): in a test join four such
objects died before the joiner's first capture, so the joiner's total was four short at the next census and the replay
digest parted with every common object equal.

And the created objects the join save left out (17 Nov): in a join 100 s into a session with a battle the session held
16 created objects at T that the joiner did not have. The joiner was 16 rows short for good, and the declared world
state stayed apart with every common object equal. Each now gets an absent row, as a gone object: the session's row
reads the same once its object has left the map.

## WORLD_STATIC rows (6 Nov 2026)

Hot join decisions 20 to 40 s after a join got a destination 1 to 3 ulps apart, computed relative to objects nothing
compared: the joiner's static objects come from its load. `native_gate_world_static` writes, at listed capture ticks,
one row per positional object whose motion the census does not hash, with the current view index
(`g_ComponentViewCacheIndex 0x38f4eb4`) and the published pose of both views (object `+0xe0` + view x `0x80`, `+0x28`:
the 0x40-byte transform). The same day it added every Zone, Sector, Cluster and Highway (a destination is composed
through `0xe8a4a0 -> 0xe8a110 -> 0x3dde10` per link) and every controllable, and the navigation ships' two raw agent
banks: the ships' timed transforms differed in rotation only on the joiner while their published poses and hashed bank
lanes were equal.

## Dead objects still in the ID map (14 Nov 2026)

X4's kill ends an object in the simulation (lifecycle `+0xd3` = 2 once KillRecursive is through, the same tick on every
client), but the object leaves the ID map only when its last handle is given up, and a client's own UI holds handles
too (its target elements, its messages). In a two-player game four dead, parentless AdSign objects stayed in one
client's map and were gone from the other's; inputs, IDs and the pilot receipt were equal, and the census stayed four
objects apart to the end while the relay called it a desync. So a mapped object whose lifecycle is 2 reads absent. IDs
are never recycled, so when a client frees it does not matter.

## The spread census (24 Nov 2026)

A stride capture read about 553,000 objects in one step, 0.75 to 0.9 s on the development PC, so every client stalled
every 1800 ticks for as long as the slowest PC took. With `native_gate_world_hash_spread = K` the capture published at
tick P is read in parts over the ticks from max(2, P-K+1) to P: at tick t up to item total x (t-first+1)/(P-first+1),
in the capture's order, into the same four roots. Each object is read at its part's tick, the same tick on every
client, so every client publishes the same state; it is not an instantaneous snapshot of P. Tick 1 stays a full
capture. A join's save tick finishes the cycle at once, so the state the package takes at T is complete. A spread cycle
refuses the per-item observers and WORLD_STATIC, which describe one tick.

## The census record (24 Nov 2026)

In a live game on two PCs, two players in two sectors, the motion root alone differed at two publications and agreed
again at the next, with every other part of every digest equal. A play session logged the four roots only, so the
object could not be named, and the session could not be run again: a rerun from its input journal is not the same game,
because the people's own UIs took shared IDs that unattended clients do not.

So every client writes, after each published capture but the first, the rows of the objects whose hashes changed since
the capture before (about 17,000 of 541,000 in that game) into one of N files beside its log, `x4lan-census-<k>.txt`
with k the capture's number mod N. Each row is fixed width: saved key, type, flags, parent key and the first 8 bytes of
each domain hash. tools/dev/census_record_diff.py names, at the first capture two clients disagree on, every object that
differs and in which domains. About 2 MB once per stride. The rows and the file are made on a writer thread, so the
publish tick only hands the record over: about 3 ms less in that step (15,500 rows, 1.9 MB).

## WORLD_CONTROLLER rows (25 Nov 2026)

The census decodes only the navigation controller, so a wreck's controller (U::LinearDecelerationController, set by the
ship's KillEvent listener) was otherwise invisible. The rows dump the whole NavigationController (0xf0 bytes), the
object's attention, the agent's two pending entries and both banks' timing words.

## Temp zones without a parent (26 Nov 2026)

X4 detaches a temp zone it no longer needs and deletes it later: the session's four temp zones of ticks around 570 were
detached by 2400 and gone by 3000. Such a zone is in no save, so a hot joiner has none, and the census at the join's T+1
parted on them alone until the next capture. A runtime-made zone (created key) without a parent now counts as gone, on
Windows and Linux alike. A saved zone without a parent is the census fixtures' top level, not a dead one.

## The camera anchor (26 Nov 2026)

X4's camera anchor (Universe `+0x428`, the save's `<cameraanchor>`: a scene with the HUD's screen positions under it)
belongs to each client's own view. `SetPlayerCameraTargetView 0x1b9230 -> 0x9faad0` passes the anchor on (`lea r8` at
`0x9facc0`), and `0x9f9fe0`, `0x9fa3f0` and `0x9fb120` do the same, so two clients watching two ships hang it under two
parents. In a showcase battle with each player watching another ship in X4's target view, the census was equal at
2,070 and parted at 2,100 in this one object: under a destroyer on one client, under a Katana on the other. An object
is now left out when it, its parent or its grandparent is the anchor. The Linux gate reads the anchor at `+0x448`.

The same day the capture built the navigation index as it read its items, so the publish no longer walks all 553,000
items once more (a cache line each, 1 to 3 ms at the publish tick).

## The nav-only hash

Seeds 2222222 and 3333333 parted at capture ticks 100/200 and 86/100 with nothing else differing, so the split sat
somewhere in the 300 ticks before. `native_gate_world_nav_stride = N` (schema 2 only) reads the navigation parts of the
indexed items every N ticks between captures, with the same capture, checks and encoding, and hashes per item: saved
key, a marker (0 gone, 1 another controller, 2 navigation), the canonical timing and motion tuples and the encoding's
flags. The soak profile runs it every 30 ticks.

## The full record at a join (5 Dec 2026)

A join sets the next record whole on the saver (its join save done) and on the joiner (its admission), so both write
their T+1 census in full (one file of about 64 MB per join), and census_record_diff names the objects a joiner starts
apart on. A full record's k file names every moving object's controller kind: the one object apart at T+1 in one test
join was an engine whose controller the census could not name on the joiner.

## A story call's speaker: no motion without a parent (17 Dec 2026)

Two players on the Terran cadet start, the story's call for player 1: in one run of two the world check parted at
7200 on ONE object, never again equal: the call's speaker (a person made at runtime just before the call, created key,
no parent), its motion hash alone (topology, health and timing equal, nothing else in the world apart through 16,200,
the per-tick parts equal, the mission alike on both). Both clients start the call's cutscene at the same tick with the
same manager state; only the render target differs (the owner's monitor, or a texture never drawn for another
player's call: md_media.md). The speaker's character plays fall on the same ticks with the same caller and seed; what
differs per PC is X4's loading and posing of the speaker for the picture (its model load took 90 ms on one client and
39 ms on the other in the run that parted, about 1 ms on both in the one that did not). A runtime-made object without
a parent is in no space and nothing in the simulation reads its motion, so its motion is no longer hashed; its
presence, class and parent still are, in every domain, so an object that is placed on one client and not on the other
still parts the census. A saved object without a parent (the fixtures' top level) keeps its motion. Windows C, Rust and
the Linux gate alike.
