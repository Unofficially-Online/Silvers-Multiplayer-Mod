# The mod's own cost per step, and a parked host (4 Dec 2026)

What the gate (`x4lan_gate_64.dll`) and the probe (`tools/dev/native_gate_probe.lua`) add to a step besides X4's
own work, how to measure each piece, what the release defaults cut, and how a PC that only hosts stops drawing.

## How to measure

| Tool | Key | What it gives |
|---|---|---|
| `FRAME_TIMING` rows | `native_gate_frame_timing` | per step, main thread: `wait_us` (the permit), `pre_us` (the gate before the step: `checks_us` the modules' checks, `created_us` the created IDs, `join_us` the waits for X4's passes, `capture_us`), `sim_us` (the MoveWorker's frame: X4's simulation with the probe inside), `probe_us`, `slot10_us` (render preparation), `rframe_us`; `hash_calls/hash_kept/hash_hashed` (pins checked, passed by their kept copy, hashed) |
| `PHASES` rows | `native_gate_phase_summary` (true: every 1800 steps, or N) | one row a window for the players' reports (the launcher keeps the last 30 in summary.json's `timing.phases`; `tools/dev/report_pace.py` prints them): `n` steps, `sps_x10` / `fps_x10` steps and drawn frames a second x10, then `<phase>=<mean us>/<max us>` a step for `frame`, `sim`, `slot10`, `wait`, `pace`, `outside`, `pre`, `checks`, `capture`, `probe`: the means of the FRAME_TIMING parts with a sum are exact window differences, `sim` and `slot10` and every maximum come from every 16th step (`sampled`); `probe` (inside `sim`) is every step's |
| `PROBE_PROFILE` rows | `native_gate_probe_profile` | the probe's frame per section, mean of 60 ticks: drains, inputs, pilot, modules (with its parts `m_view`, `m_region`, `m_ids`, `m_trace` .. `m_rng`), sample, capture (the spread census), digest, log; `alloc_bytes`: what the frame allocated in the UI's Lua state |
| the sampler | `native_gate_sample_profile=<ms>` | MoveWorker stacks: time inside the gate's hooks while X4 simulates (`tools/dev/census_profile.py`) |
| the switch | `native_gate_overhead_off={checks=N, rows=true}` | a test build's A/B: the gate's per-tick module checks on every Nth tick only (0: never); no probe rows but ERROR rows and the stop. The difference to a run without the key is the piece's cost |
| the census, the statuses, the traces | `native_gate_world_hash_stride`, `native_gate_status_stride`, `native_gate_trace_stride` | their own keys: a run with another value measures them |

`tools/dev/perf_stats.py` and `tools/dev/release_check.py perf` give steps a second for whole scenes.

## The map (4 Dec 2026)

Three players in three far-apart sectors, a battle around two of them (62 ships), 150 ms round trip, X4 9.00, three
clients on the second test PC beside other agents' X4. Client 1's means per step in ms, before (the p2-all head
ec821df34, 9,940 steps) and after (09981fdae, 8,744 steps); the third column is the same scene with two players
(6,000 steps). All three runs in sync to their end.

| Piece | Thread | before, 3 | after, 3 | after, 2 |
|---|---|---|---|---|
| the whole step | | 88.7 | 96.9 | 68.8 |
| X4: the step's simulation (`sim_us` without the probe) | MoveWorker | 43.0 | 46.8 | 33.4 |
| X4: render preparation (slot 10) and the extra frames | MoveWorker, main | 4.1 + 4.9 | 4.8 + 5.3 | 3.5 + 4.1 |
| the wait for X4's passes before the step (`join_us`) | main | 39.3 | 46.1 | 31.3 |
| **ours: the probe's frame** | MoveWorker | 2.43 | 2.02 | 1.72 |
| ... its modules section (the view points' latch, the stand-in cameras, the status rows) | | 1.44 | 0.96 | 0.81 |
| ... the pilot inputs | | 0.42 | 0.37 | 0.28 |
| ... the spread census (`world_scan`) | | 0.36 | 0.38 | 0.37 |
| ... the tick's log lines | | 0.02 | 0.10 | 0.08 |
| ... inputs, sample, digest, drains | | 0.15 | 0.16 | 0.13 |
| **ours: the pin checks** (316-342 a tick, 18-27 hashed, the others by their kept copy) | main | (in 0.8) | 0.68 | 0.60 |
| **ours: the created IDs** (every live created ID looked up, the tick's new ones named) | main | 0.52 | 0.56 | 0.43 |
| ours in all | | ~3.7 | ~3.3 | 2.75 (p99 5.1, max 47: a census publish) |

- Our own code is 3 to 4 % of such a step. The step's size is X4's: its simulation, and the main thread's wait for
  X4's region pass, which the gate runs to its end before the step (`REGION_PASS mode=sync`: busy on every other
  tick, ~80 ms each time). That wait belongs to the work on X4's passes, not to this page. It
  also moves with the PC's load: 39 ms in the first run, 46 ms in the second, with nothing of it changed, so the
  two runs' steps a second (11.3 and 10.3) say nothing about the code between them.
- The log was the large piece: 33 `DebugError` calls a tick and 8.1 MB a minute per client, now 1.4 calls and
  1.7-2.0 MB (below). The probe's frame lost 0.4 ms with it.
- A step's time is two-humped (a tick with the region pass, a tick without), so its median says little: two
  players, after: mean 68.8, p90 105.6, p99 117.6, max 343 ms, 2 of 6,000 steps over 250 ms.

### Before and after on the same head (two players)

The same scene with two players, the p2-all head a372149c0 against this branch merged with it (490b390ea), one
slot of the second test PC each, back to back, ticks 900..8000, both in sync to tick 9000 with no error row:

| | before | after |
|---|---|---|
| steps a second | 13.9 | 14.0 |
| step: mean / p99 / max ms | 72.1 / 128-129 / 321-381 | 71.5 / 123-124 / 319-487 |
| our code: mean / p99 / max ms | 3.5 / 6.2 / 46 | 2.96 / 5.6 / 39 |
| the probe's frame | 2.2 | 1.8 |
| the wait for X4's passes | 32.2 | 32.6 |
| X4's simulation | 37.8 | 37.1 |
| log, MB a minute (calls a step) | 6.8 (21) | 2.0 (1.4) |
| CPU cores per client | 1.35-1.38 | 1.34-1.37 |
| GPU 3D per client | 3.2-3.3 % | 2.9-3.1 % |

The probe's modules section by its parts (after, ms): the stand-in cameras with the view scenes 0.69 (`m_region`:
`gate.region_camera_frame`, work of the simulation's own machinery, not a check), the saves 0.06, the players
0.03, the view points' latch 0.02, every other part under 0.02. The probe's frame allocates 37 KB in the UI's Lua
state per step (`alloc_bytes`).

Left as they are, on purpose:
- The pin checks stay on every tick. They are what stops a session whose hooks lost their bytes before it can
  drift (and name the module); on every 30th tick they would save 0.6 ms a step. `native_gate_overhead_off =
  {checks=N}` measures it.
- The created IDs' sweep stays on every tick: a created ID retires in the tick its object goes (the tick is in the
  digest), and X4 gives a freed runtime ID to the next object at once, which must not find the old entry.
- The census stride (1800), the digest of every tick and the status rows' cadence: unchanged.

## The radar's zone lists (`GRAVIDAR_WIDE`): a level that looked like a fault

Before the gated radar scan the gate puts every sector's zone list into an order that is the same on every PC
(saved ID, then created ID, then runtime ID) and puts X4's order back after the scan. A zone with neither a saved
nor a created ID is a tempzone that X4's region thread made at a cell of a field around a player; the status row
counted those as `unmapped`, summed over the steps. The sum grows by the level at every step, so the degraded
watch wrote one `ERROR DEGRADED status=GRAVIDAR_WIDE unmapped=N (+6600)` row a second in the user's 60 Hz game of
4 Dec from the moment the player flew into a field (13 such zones a step before, 110 a step at the highway's
entry; 185 a step, constant, in the two-player battle above). It is no slow path: an unnamed zone costs the same
failed lookup as a named one's hit.

- The row now has `unnamed` (the sum, for the comparison between the clients), `unnamed_now` (the last sort's
  count) and `sort_us=sum/longest` (the sort and its settle, measured); the watch no longer takes that row's
  count (`D.WATCH_NOT`, also for an older gate's `unmapped`). `failures` and every other row's `unmapped` stay loud.
- What grows in a field is X4's own work per region cell and the gate's waits for X4's passes (the region pass,
  the nav mesh builds), not this sort.

### The sort's kept plans (`native_gate_gravidar_plans`)

The sort read every zone of every sector list at every step (two guarded reads a zone) and asked the identity
tables for its key: ~2,500 zones a step in the battle, 0.9 ms of the step in the sample of 3 Dec, to find the
same order as the step before nearly every time. The gate keeps a sector's plan now: the zones' runtime IDs in
address order, their keys and classes, the permutation and the counts. A sort whose runtime IDs equal the kept
ones takes the kept permutation; the zones without a saved ID (the created and the unnamed ones) are asked
again whenever the created table's generation is another, and the sector is planned anew when one of them
answers differently. A saved ID belongs to its runtime ID for as long as the identity table is sealed; the plans
are used only then and dropped when the table is sealed anew. The runtime IDs are read in one guarded pass. The
order, the counters and the order digest are those of the full plan (the gate test compares them); the
permutation, the neighbour remap, the settle and their checks are unchanged. The row has
`plans=taken/made asks=N`; `native_gate_gravidar_plans=false` plans every sector at every step (the
measurement's "before").

In the two-player battle of 4 Dec (second test PC, 8,400 ticks): 153 sector plans taken a step, 0.4 made, about
375 keys asked (the zones without a saved ID: the created table changes at every step of a battle); the sort and
its settle take 0.69-0.71 ms a step, of which the permutation of ~1,600 groups in ~122 sector lists and its way
back are the larger part. Both clients had the same order digest and the same plan counters at every row.

The same head with the plans off against on, two runs side by side on the second test PC (4 Dec, the same battle,
8,400 ticks, both in sync to the end): 0.76 and 0.77 ms a step off, 0.63 and 0.67 ms on. The plans save about
0.1 ms of a step (15%); the permutation and the settle are the rest and are done at every step either way.

## The gate's stack walks (`native_gate_unwind_fast`)

Some hooks of the gate answer by who called: `view_ui_scope` (`determinism/attention/view_points/view_points.h`) is asked at every
evaluation of an object's level on the frame thread that no flag has classified yet, and looks through up to 62
frames for a camera event, the UI's Move or the render's Move; `animl_local_context`
(`presentation/render/anim_listeners.h`, the animation clock's caller) looks for the component cache build; a dozen others
walk less often. Every walk went frame by frame through Windows' unwinder (the function table lookup and
`RtlVirtualUnwind`). In the sampled two-player battle of 3 Dec the two callers above were 1.84 and 1.44 ms of a
step, 3.3 of the 3.4 ms the gate's own code took.

A flag set at each scope's entry would need an entry and an exit hook on every one of those X4 functions (the
camera's body, two Move functions, the cache build), in hot code, and is only the same answer if every way out is
hooked too. The walk stays; a frame got cheap instead (`x4/unwind.h`, "kept unwinds"):

- What the unwinder does at a return address is fixed while the code there is the same: the frame's size and
  where the caller's saved registers lie. The first walk through an address takes both from the unwinder's own
  answer (its context pointers) and keeps them by the address, with 32 bytes of the code at it, the frame
  register's distance from the stack pointer where the function has one, and the generation of the gate's own
  stub entries.
- A later walk applies the kept frame: a table lookup, the 32 bytes compared with the memory, the distance
  compared, a few loads. Anything that does not match takes the unwinder for that frame, as before, and is
  learned again. Only X4's image, the gate's own module and the gate's stubs are kept; every other module's frames
  go through the unwinder every time.
- The answers are the unwinder's by construction, and checked: every 256th walk is made both ways and compared.
  A difference counts in `fast_failures` (the `UNWIND` status row; the degraded watch makes it an ERROR row),
  the full walk's frames are the answer, and the kept unwinds are off for the rest of the session.
  `native_gate_unwind_fast='verify'` compares every walk (tests), `false` switches them off (the measurement's
  "before").
- The `UNWIND` row is written on every status tick now: `captures`, `fast`, `hits` and `misses` (frames taken
  from the table and from the unwinder), `learned`, `verified`, `fast_failures`, and `walk_us`, the time inside
  the walks summed over every thread (processor ticks around each walk).

Measured on 4 Dec (second test PC, X4 9.00, two players far apart in battles, 150 ms round trip, 8,400 ticks):

| | walks a step | per walk | per step |
|---|---:|---:|---:|
| every walk made both ways (`'verify'`) | 1,950-1,970 | 2.35 us | 4.6 ms |
| kept unwinds (the gate's own value) | 1,900-1,920 | 0.74-0.76 us | 1.41-1.45 ms |
| the unwinder alone (`false`, the "before") | 1,900-1,920 | 1.48-1.49 us | 2.82-2.86 ms |

The last two lines are one pair of runs side by side (the same head, `false` against the gate's own value, both
in sync to tick 8399 with no error): the kept unwinds halve the walks, 1.4 ms of a step. Steps a second were
14.4 without and 14.6-14.8 with them; with two runs sharing the PC that difference is inside the noise, the
figures per walk are measured in the gate.

- The verify run compared every walk: 14,944,138 on client 1 and 14,769,995 on client 2, `fast_failures=0`,
  `faults=0`, in sync to the last tick, no error row.
- 94% of the frames come from the table. 1.7 frames of a walk belong to other modules (the thread's start in the
  system libraries, Lua) and go through the unwinder.
- What is left is the number of walks, about 1,900 a step: the next section.

### Fewer walks: the frame thread's scope flags (`native_gate_scope_flags`)

A profile of the far-apart battle on rc3 (5 Dec, stack samples of the frame thread) had the walks at 1.25 ms of a
step, kept unwinds and all, and 1.0 ms of that under the animation clock's context: it asks `view_ui_scope` (one
walk of up to 62 frames) and then looks for a cache build (a second walk of 32) for every sequence it may hold. 90%
of those samples had no `BuildCache` on the stack; not one view walk had a frame of the camera events' function.

Both walks answer "is function F active on this thread", and a return address in F's body is on a thread's stack
only while F is active there. The gate counts entries and exits instead (`core/scope_flags.h`):

- The camera events' function `0x97dff0`, `U::Component::BuildCache` and the render's `Move` get an entry jump to
  a wrapper that counts up on the frame thread, calls X4's function through a trampoline and counts down when it
  returns or an exception unwinds through it. Other threads pass through. The UI's `Move` has such a count already
  (`uirep_ui_depth`, the replay's entry hook).
- While the counts a question needs are zero, its walk could find nothing and is not made: the view scope is then
  what its flags alone say (`view_ui_scope_of` with no frames), the cache question is "no". While one is not zero
  the walk runs as before and decides, with its own frame limits. So the answers are the walk's by construction.
- The counts start at the install, inside a frame. They are used from the first entry of the UI's `Move` on the
  frame thread whose stack, walked to the thread's root, holds none of the three bodies (`ready=1`), and for that
  thread alone.
- Checked: every 256th spared walk is made anyway and compared; `native_gate_scope_flags='verify'` compares every
  one. A difference, or a foreign change of one of the three entries (checked on every gate tick), counts in
  `failures=` of the `SCOPE_FLAGS` row (an ERROR row through the degraded watch), the walk's answer is the one given,
  and the flags are not used again in the session. Nothing here stops a session; a refusal at the arming is an ERROR
  row and the walks go on.
- The three entries are pinned by other modules too (the region camera, the animation listeners, the render split,
  the join): their pins read X4's bytes through the gate's patch view, and the join takes the jump for one of ours.
  `tests`: `core/tests/test_scope_flags.h` installs on a mapped X4.exe of either build and runs X4's own render `Move`
  through the wrapper.

A default (`native_gate_scope_flags=true`); `false` leaves the entries alone (the measurement's "before"). Left as
walks: the created IDs' caller (`rid_frames_of`), the view rows' trigger and the UI's lazy queries, 0.2 ms a step
together in that profile, and the clock's questions inside a cache build.

Measured on 5 Dec (second test PC, X4 9.00, the two-player far-apart battle, 150 ms round trip, 8,400 ticks, two
runs side by side in each round, all four in sync to tick 8399 with no error and the same ERROR rows as each other;
client 1, client 2):

| | walks a step | their time a step |
|---|---:|---:|
| flags off, round 1 | 1,993, 1,960 | 1.76, 1.72 ms |
| flags off, round 2 | 2,043, 2,019 | 1.88, 1.86 ms |
| flags on (the default) | 376, 386 | 0.42, 0.42 ms |

- `'verify'` (round 1, beside the first off run): the view question was asked 7.28 and 7.17 million times and spared
  all but 92 of them, the cache question 5.82 and 5.71 million times and spared 5.29 and 5.11 million (91% and 90%);
  every spared one was walked and compared: `failures=0` on both clients. With the flags on, 28,449 + 20,644 and
  28,006 + 19,973 of them were compared (every 256th), `failures=0`.
- The flags were ready at tick 1 (the first entry of the UI's `Move`), `intact=1` to the end, `busy=0` at the install.
- Entries counted in 8,360 ticks: `BuildCache` 83.9 million (10,000 a step), the render's `Move` 9,600 to 10,000,
  the camera events' function 26. The wrapper's cost at 10,000 entries a step is not measurable beside the cache
  build itself (1.7 ms a step in the profile).
- So the walks cost 1.4 ms a step less (of 38 to 41 ms). The steps a second of the pair do not show it: 24.2 with
  the flags against 24.8 without, because the two runs did not have the same machine. Every part of the step the
  change cannot touch (the pin checks, the created IDs, the probe's pilot inputs, capture and digest) took 6 to 11%
  longer in the run with the flags, and in round 1 the run that walked and compared everything was 0.2 ms a step
  faster than the plain one beside it. A profile of the frame thread, or the pair again with the slots swapped,
  would settle the wall time; the times above are measured inside the gate around each walk.

## On the highways (`perfhw`, 5 Dec 2026)

The highway scenarios (`action_tests.py highway_laps`, `perfhw`) never rode before 5 Dec: snapshot 005's player
knows Argon Prime alone (1 sector of 152, no gate of 323), and X4's autopilot from the map plans over known gates
and highways only. Plain X4 without the mod does the same from the same place
(`tools/dev/plain_control/x4mp_plain_control`, run with `laptop_run.py vanilla --extension`): X4 reports no path
(estimate -1), the ship flies off and stops 2 km beside the gate, at the spot where the mod's players 1 and 2
stopped; with unknown gates allowed it joins the local highway, jumps and rides. The scenarios make their route
known first now (script op `known_obj`), and `perfhw` rides on after an exit (`--rides-only`). Player 1 alone then
rides as plain X4 does (the first ride 22 s after the start, 37 s in Hatikvah's Choice's highway).

Two players, 150 ms round trip, X4 9.00, second test PC, 12,000 ticks, both runs side by side and in sync to the
end with no error: player 2 jumps to Hatikvah's Choice I, rides its highway into Silent Witness I and then rides
the ring highways and their gates on (in a highway from tick 1,121 to tick 9,483 at least, but for a moment at
each change; measured over ticks 1,100 to 11,900); player 1 waits in Grand Exchange I. The same DLL with the kept unwinds and the kept sort plans off, and on:

| per client (1, 2) | off | on |
|---|---|---|
| steps a second | 29.3, 28.6 | 28.9, 28.3 |
| step: mean / p99 / max ms | 34.2, 35.0 / 110, 107 / 1,233, 1,214 | 34.7, 35.4 / 116, 110 / 1,644, 1,619 |
| steps over 100 ms / over 250 ms, of 10,800 | 120, 118 / 7, 3 | 119, 119 / 8, 4 |
| stack walks a step | 218, 366 | 218, 365 |
| ... their time a step | 0.38, 0.51 ms | 0.23, 0.30 ms |
| the radar sort a step | 0.83, 0.83 ms | 0.73, 0.73 ms |
| the probe's frame, pin checks and created IDs | 4.1, 3.9 ms | 4.1, 4.0 ms |

- The scene runs at the session's 30 steps a second on that PC, so steps a second say nothing here; the two
  switches save 0.25 to 0.3 ms of a 34 ms step. The rider's client makes more stack walks than the waiting
  one (366 against 218 a step).
- The worst steps are not ours. The longest of each run (1.2 and 1.6 s, at another tick in each run, both clients
  at the same tick) is the wait for the tick's inputs (`wait_us`), nothing inside the step. The next ones are X4's
  simulation at the same ticks in both runs (5841: 330-430 ms, 7361: 240-430 ms, 4069: 240-270 ms) and one wait
  for X4's region pass (7363: 245-270 ms): the rider's arrivals, the subject of the work on the arrival freeze.
- The scenario's own hop model does not fit X4: X4's autopilot to a gate flies through it and ends on the other
  side, where the ship drifts back into the ring highway and rides on without the autopilot (plain X4 does the
  same). `highway_laps` waits for a stop in front of the gate and reports the long ride as `stuck`; for the
  benchmark the endless ride is the load that was wanted.

## The path determinism walk (`native_gate_path_det_fast`, 5 Dec 2026)

**Profile.** 2 clients, battle session, stack samples. `path_det_frame` costs 1.29 ms a step:
- the batch walk, 0.54
- key lookups, 0.14
- X4's own refresh work, 0.25
- our loop, 0.15
- `NAV_LOCAL_HOLD`'s hook on each refresh, 0.09
- the order/stamp hash, 0.08

**What `native_gate_path_det_fast` does** (on by default):
- the walk calls X4's refresh directly (hook cost gone);
- it asks only the created table for a member the sealed saved table did not know;
- it hashes 64-bit words (`hash_v=2`).

**Proof.** Check mode found 0 key mismatches in 1.09M checks, and both runs stayed in sync.

**Gain.** Only about 0.06 ms a step: the key cache is positional (`path_det_seq[k]`), and the hash's samples are memory stalls.

**Parked for later.**
- **A runtime-keyed key cache.** A map runtime → (saved, class, created generation, sealed miss), shared by the travel
  snapshot. It keeps its answers when the batch list shifts: the 33% of frames with a rebuild gave 24.9M full lookups in
  pda. Expected about −0.15 ms a step; check mode compares every reused answer.
- **Skipping the walk when the batches are unchanged** (up to 0.54 ms a step). It needs X4-side change signals: batch
  assign/remove, controller replacement, runtime ID changes. Before trusting any signal, a check mode walks every frame
  and compares.

## The log (`native_gate_row_detail`)

A `DebugError` call is one write of X4's log, and X4 puts a separator line before and after it. The rows "written
at once" were one call each. In a 3-player battle with the players far apart that was 33 calls a tick and
8.1 MB a minute per client: 48% `PRESENT_RNG_ROW` (an effect that took runtime IDs: 28 rows a tick, every one of
them `shared=0`, the expected case), 32% X4's separator lines.

- `release` (the probe's value in play mode, so in every release kit and every `build_play_overlay.py` session
  without `--full-logs`): the rows a frame writes at once join the frame's batch, which goes out in calls of up
  to ~6000 bytes when the frame closes, before the tick's own lines, before any ERROR row and before a stop or a
  failure. The rows are the same, in the same order; a crash inside a frame loses that frame's rows at most.
  `PRESENT_RNG_ROW` rows with `shared=0 kind=0` are counted, not written: `PRESENT_RNG_QUIET tick= rows=` on the
  status ticks, and the last 256 are kept and written before a stop or a failure (`PRESENT_RNG_HELD rows= of=`
  and the rows). A row with shared IDs (the one that names a cause), every row of a trace window and every other
  family are written as before.
- `full` (test runs, `--full-logs`, or `--set native_gate_row_detail='full'`): every row at once, one call each,
  as before.

Nothing of the comparison changes: every tick is sampled, hashed and reported, the census runs at its stride, and
the desync report reads the same rows.

Proof with the release rows (4 Dec, second test PC, two players far apart, 150 ms): a seeded desync
(`X4LS_TEST_DESYNC=2:7000:world`) was named by the relay at tick 7000 for slot 2 at once; the census at 7200
differed and named 2,893 objects (the capture at 5400 had agreed), and the kept `PRESENT_RNG` rows were written
at the stop.

### A hosted game's log (`native_gate_log_rows`)

A client's log grew by about 117 MB an hour at 30 Hz (the 35 Hz hand test of 6 Dec, after its start): 76 MB module status
rows every 60 steps, 20 MB `RUNTIME_IDS_CALLER`. In a release's hosted, continued and joined games the launcher sets
`native_gate_log_rows = 'hosted'`: status rows every 240 steps, the caller table every 1800 (an estimated 45 MB an hour).

- The status ticks between still ask every module. The rows of the last 8 such ticks are kept in memory and written after
  one `STATUS_ROWS why= first= last= ticks=` line: before a stop or a failure, and once this client hears of a desync (the
  relay's word, about a second later) or of a dropped player. So the rows before any of these are in the log as before.
  From a desync or a drop every status tick is written for 1800 steps, and the caller table once; a stop writes the table
  too. Only a crash of X4 itself loses the kept rows (up to 240 steps of them, where it was up to 60).
- Every row again: `--set "native_gate_log_rows='full'"` in the session (every player), or `X4LS_LOG_ROWS=full` in one PC's
  environment. `x4ls play`, hand tests and action tests never have the thinner log.

## A parked host (`native_gate_parked`, `X4LS_PARKED`)

See docs/LAUNCHER.md "A parked host" for the switch. The gate's part is `presentation/render/parked.h`:

- FrameTick (0xfa2d70) tests the frame's render flag (`[frame+0x1e4]`, 1 from the constructor, read there only)
  twice after the step's simulation. The first test guards the dynamic mesh uploads, the render list buffer's
  clear and the buffer flip; the second one (`je` at 0xfa344d) jumps over begin, draw and present to X4's own
  frame end without a picture (0x104d460, 0xfa4030).
- The flag itself must stay 1: with 0 the render list buffer that the MoveWorker's render preparation fills is
  never cleared. The module changes the second branch only: `je` becomes `jmp` for a step without a picture, on
  the main thread before the step's FrameTick, and `je` again for the one step of every N that is drawn.
- The site lies inside the midstep module's pin of that code (0xfa3384, 0x105 bytes), which the build table maps
  for both X4 builds; pin checks see X4's byte through the gate's patch view. At the gate's stop the byte is X4's
  again. A byte that is neither X4's nor the module's stops the gate (245) and is never overwritten.
- Not skipped: the MoveWorker's slot 10 (render preparation). Every other client runs it, the simulation's
  guards around it (the render RNG split, the local runtime IDs) assume it, and skipping it on one client is a
  bigger step than leaving out a picture.

Live on 4 Dec (second test PC, X4 9.00, two players far apart in battles, 150 ms, `X4LS_PARKED=1:30`, 8,400
ticks): in sync to the last tick, no error row; `PARKED_STOP stage=restored stride=30 skipped=8123 drawn=280
failures=0`.

| | parked host (client 1) | the other client | client 1 without parking (run of the same scene) |
|---|---:|---:|---:|
| GPU, 3D engine | 0.4% | 3.1% | 2.9% |
| GPU memory | 1.76 GB | 1.75 GB | 1.87 GB |
| processor | 1.31 cores | 1.41 cores | 1.34 cores |
| the frame's render part of a step | 0.8 ms | 6.6 ms | 6.8 ms |

Parking frees the GPU. The processor saving is small in a battle: the simulation is the load there, and the
MoveWorker's render preparation still runs (see above).

The earlier start was a Vulkan layer that discards the draws of test clients (`VK_LAYER_X4MP_discard`, branch
`contrib/ferrite-testpc`, not merged): X4 still records every pass on the CPU and the GPU does nothing. The gate's
branch needs no layer and saves the CPU side as well; the two can be combined.

## Arrival loads: keep and preload (`native_gate_shape_keep`, `native_gate_shape_preload`)

The `sync` shape order loads a missing collision file synchronously on the MoveWorker. In `perfhw` most of the rider's
arrival hitches are those loads. X4's cache drops a file once only the cache holds it (the collector 0xb2b90 in every
Scene::Step), so the same files loaded again and again. Two players, 150 ms, 9.00, 12,000 ticks, mixed runs (one client
with, one without), all in sync to the end:

| run | client with | client without |
|---|---|---|
| mix1, keep | 1,330 loads, 0 repeats; 1.40 s after tick 600 in 34 windows of 60 ticks, worst 186 ms | 3,207 loads, 1,884 repeats; 2.47 s in 70 windows, worst 224 ms |
| pre1, preload by asset type | 47,800 files of every kind queued, private 12.3 GB (9.6 without); loads slower | keep only |
| pre2-pre4, preload filtered | nothing queued (refused) | keep only |

- Keep (a session default, rc3) holds one reference on every collision file the builder asked for: a file loads
  once a session, for about +60 MB private.
- Preload (off; measurement key) would load every collision file in the background before it is needed. The builder's
  keys are of X4's generic file type 15 (60,000 entries, 43,394 registered), and nothing found so far tells a
  collision file from any other there: every registered entry has the same factory (+0x50; pre3: 43,394 of 43,394), and
  the entry's +0x28 is not an MSVC std::string (pre4: every one of 59,856 reads refused). The count guard refused each
  time, so pre2-pre4 cost nothing. What is left after keep is first visits: about 0.9-1.4 s of loads after tick 600 in
  `perfhw`, worst windows 80-200 ms. A next try needs the file name of an entry (the loader's open call 0x14baa42
  gets entry+0x28 and the factory object; read what it does with it), or the list of a sector's collision keys.

## The mod's overhead after rc3's batch 30 (6 Dec 2026)

Two real clients on the second test PC, the 62-ship battle (spawned by client 1 alone), X4's hotfix, 150 ms, in sync to the
end (tick 12,640). Client 1's step is 36.4 ms: 1.9 the main thread's wait for the mass traffic and region passes, 6.6 the
pathing pass and our work around it, 1.7 the radar, 4.3 our own code in many pieces, the largest the created IDs' sweep
(0.6, main thread) and the census (0.4). Tools: an external stack sampler of the MoveWorker, and of the Gravidar, mass
traffic and region threads.

What the threads behind the waits do, ms per step:

| Thread | busy | of it |
|---|---|---|
| mass traffic | 2.15 | 1.8 in SetEvent: X4's reader locks signal at every release, nobody waits |
| region | 1.66 | 1.34 our own `rc_fs_generate` (quiet cells), 11,255 cells a pass against 37 regions each |
| Gravidar | 5.1 | 2.4 walking the published objects for the radar ones (0x85dbe0: cache misses), 0.65 unit lookups, 0.7 the pair checks, 0.45 the applies, 0.3 poses |

Much of our own code's time is memory X4 reads next anyway, so removing a hook does not save its whole share.

### Check turns (`native_gate_check_turns`, 16 in the gate)

Ten modules' checks read most of the code the gate compares each tick: the region camera's pins, the exact reciprocal's
windows, the solver sites (2,299), view points, mass traffic, temp zones, order canon, shape order, nav octree, nav mesh.
They run at every 16th gate tick, each at another one, so a change there still ends the session within about half a second.
On every tick stay: every module's failure counter, all other checks, and `gate_sites_owned` (every module's own hook
sites). 1 is the measurement's "before". In the run above, client 1 with 16 and client 2 with 1: the checks took 0.55 and
1.16 ms a step.
