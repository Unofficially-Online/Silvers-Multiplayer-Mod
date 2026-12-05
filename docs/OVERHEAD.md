# The mod's own cost per step, and a parked host (4 Dec 2026)

What the gate (`x4lan_gate_64.dll`) and the probe (`tools/dev/native_gate_probe.lua`) add to a step besides X4's
own work, how to measure each piece, what the release defaults cut, and how a PC that only hosts stops drawing.

## How to measure

| Tool | Key | What it gives |
|---|---|---|
| `FRAME_TIMING` rows | `native_gate_frame_timing` | per step, main thread: `wait_us` (the permit), `pre_us` (the gate before the step: `checks_us` the modules' checks, `created_us` the created IDs, `join_us` the waits for X4's passes, `capture_us`), `sim_us` (the MoveWorker's frame: X4's simulation with the probe inside), `probe_us`, `slot10_us` (render preparation), `rframe_us`; `hash_calls/hash_kept/hash_hashed` (pins checked, passed by their kept copy, hashed) |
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

## A parked host (`native_gate_parked`, `X4LS_PARKED`)

See docs/LAUNCHER.md "A parked host" for the switch. The gate's part is `lockstep_parked.h`:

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

The earlier start was a Vulkan layer that discards the draws of test clients (`VK_LAYER_X4MP_discard`, branch
`contrib/ferrite-testpc`, not merged): X4 still records every pass on the CPU and the GPU does nothing. The gate's
branch needs no layer and saves the CPU side as well; the two can be combined.
