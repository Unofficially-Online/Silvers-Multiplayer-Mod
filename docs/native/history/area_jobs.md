# Area jobs: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/threads/area_jobs.h`.
Newest last.

## 2026-11-16: the resource areas

The periodic saves of a two-client session that split 47 minutes in showed that the saves of minutes 20, 30 and 40,
all taken while the session still counted as in sync, already differed in one thing: a sector's resource areas (the
mining regions' yield) had their next activation scheduled a few ticks apart on the two clients, in both directions
(`<event event="resourceareaactivated" time="4405.459" .../>` against `time="4405.392"`): one area at minute 20,
four at 30, eight at 40. The world census did not cover those records, so the session ran on; miners then found
different resources, FindClosestResource made a temp zone on one client that the other did not need, and the runtime
IDs parted (the split the relay finally named; the same four allocation stacks under Sector::CreateTempZone in two
sessions).

Mechanism (X4 9.00, static). A sector asks for an area's content through its spatial query request (`0x7801c0`),
which ends by queuing a job on the JobThreadManager (`0x78057a`: QueueJob `0x14bc2d0`, callback thunk `0x7bbc70`,
payload {query object, body `0x77e200`, .., cleanup}). The body runs the spatial query on a job thread and ends by
posting an event on the sector through the deferred post (`0x77e693`: PostEventDeferred `0x99a720`, event vtable
`0x2ba5cd8`). A job thread never syncs its TLS game time, so that event is due "now": the simulation takes it in
whichever tick the job happened to finish before. The sector's handler (`0x7805b0`, through its vtable entry
`0x785170`) then stamps the area with that tick's time (`+0x90`) and posts U::ResourceAreaActivatedEvent with it. A
few milliseconds of job time decide the tick; two clients on one PC, or one of them under load, differ.

The fix: that QueueJob call is answered here and the job runs at once on the asking thread, the way the pathing
batch jobs do (`determinism/navigation/travel_determinism.h`): the callback thunk on the caller's own payload, with
a job thread's TLS context (game time 0, the published view, a random stream keyed by the tick), so what it posts is
there at the tick of the request on every client. With it the saves of minutes 10 to 60 of a session were equal,
and the session passed minute 47. The first arming was refused because nobody had made the slots' near page yet;
the arm makes it now.

## 2026-11-16: the construction sequence

The same session split at minute 61 (like two sessions the night before): the construction ID counter (`0x38f4dd0`,
in the pilot digest's UIBUILD field) stood 7 apart at one tick, with the world's saves equal 49 seconds earlier. One
of the counter's users is the construction sequence generator (`0xd5c6f0`), and the script action
create_construction_sequence (`0xc24970`) either calls it or QUEUES it (`0xc25003`: the same QueueJob, thunk
`0xe77630`, the same payload shape): a station's planned modules then got their construction IDs, and their random
picks, on a job thread at whatever tick it ran. The same answer: the job runs at the request. With both sites a
two-client session ran its 100 minutes in sync (82 area jobs and 25 construction jobs on each client; the saves of
minute 90 equal but for the listing order of the economy log's removed stations, whose IDs agree).

## 2026-11-16: the resource probe

Found by reading every QueueJob call of the image, not seen in a session: a resource probe's scan. The probe asks
through `0x76af50`, which queues at `0x76b288` (thunk `0x7bb5d0`, body `0x76ae40`). The body measures how much of a
resource area the probe covers and posts U::SetDetectedResourceAreaOverlapFractionEvent (vtable `0x2ba5ca0`) on the
sector with the job thread's game time, 0, like the first job: the area's detected fraction changed in whichever
tick the job finished before. It runs at the request as well. The image's other QueueJob calls are physics, pathing
(`travel_determinism.h`), graphics, XML output and the save list's directory scan (`0x9e5fc0`); none of those post
into the simulation this way. Run live with a script op that places a probe at the galaxy's first ore (a probe in a
sector without resource areas asks for nothing): each probe asked for four scans, and both clients ran them at the
request.

Any other job through these calls, or a payload that is not that site's job, is queued as X4 queues it, and so is a
job asked by a thread without the game's thread context. Each site is pinned (the asking block, the thunk, the body)
and goes in alone; a build that differs keeps X4's call.

## 2026-12-02: both X4 builds

Addresses map to the hotfix build through the build table.

## 2026-12-06: deferred area jobs (spikes)

Running the area job at its request put its whole cost on the simulation thread, and so on every client's step.
Spike stacks (`diagnostics/census/sample_profile.h`, stack0=) showed it under a script action (`0xbf6970` ->
`0x7812a0` -> `0x7801c0` -> this call -> the body `0x77e200`): a resource area placed by random tries, each try a
spatial query of the sector's regions (`0x96f9d0`, recursive `0x96fc20`) down to U::SplineTubeBoundary (`0x9728d0`)
and Math::BezierSpline's closest point (`0x14e55f0` -> `0x14e5010`, logf). In three test sessions of two and three
clients six or seven such jobs in 9 minutes made steps of 46-101 ms, and one of 587 ms on every client.

Now the job runs where X4 runs it, on a JobThreadManager thread, while the simulation goes on, and only its result
is placed on the tick. The request at tick T queues it (QueueJob, X4's own job threads, a thunk of ours) with the
same context as before (no synced game time, the published view, the stream keyed by T and the job's place in T).
The body's one post, the sector's event at `0x77e693`, is taken from that thread and kept. At the gate tick of T + 30
(main thread, the move worker joined), in request order, the gate waits for the job if it is still running and makes
that post. So every client posts the same event at the same tick, as the inline run did at T; the sector's area is
activated a second later. A job still running at its release tick is waited for there, on every client that has not
finished it (the post exists only once the body returned; a job that broke off posts nothing), so no client posts
early, late or in part.

What the body reads (9.00): the query object, which the asker `0x7801c0` fills on the simulation thread at the
request (the sector's weak reference `+8`, the resource definition `+0x10`, by value: the candidate entries
`+0x20..+0x30` of `0x110` bytes with their transforms composed at the request, `0x3dde10` / `0x96e220`, and the start
transform `+0x40`); the definitions those name (the resource's region definition `[+0x10]+0x20/+0x28`, the regions'
boundaries: U::SplineTubeBoundary and its Math splines, made with the galaxy, never changed by a step); its keyed
stream and game time 0. Nothing in it reads a live object's state, which is how X4 itself runs it beside the
simulation. The result is hashed (AREA_JOB_ROW hash=: the query's two flags `+0x38/+0x39` and the transform found
`+0x40..+0x80`; q= the raw bytes) so clients can be compared. The six padding bytes between flags and transform are
left out: they hold whatever the heap left, and were the only bytes two clients' dumps differed in.

The body lets its own reference to the sector go after the post (`0x77e6aa..0x77e6ce`); a kept post holds one of its
own, let go the same way at the release.

A save (periodic, milestone, a player's, a hot join's) gets a window: from T - 6 to T a request runs at once and a job
in flight is released at the window's start, so no save holds a job in flight and a joiner starts with none, as every
session client. A full table, a refused QueueJob or a job asked outside an admitted frame runs at once as before. A
job that does not end within 30 s stops the gate (reason 259). Off in mixed Windows/Linux sessions (no Linux twin of
the deferral).
