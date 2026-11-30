# Busy wharf performance (27 Nov)

The scene: the showcase take `wlapse`. Twenty player-owned ships dock and undock in a Terran wharf's hangar, and both
players are docked inside it. Each run was a pair on one PC, both clients in the hangar, the wlapse plan to tick 7,240,
measured from tick 600 on.

| run | tree | ticks/s | step p50 | p90 | p99 | max | steps over 500 ms |
|---|---|---|---|---|---|---|---|
| sync1 | p2-all before 1bd820dc, nav mesh 'sync' | 5.95 | 136.6 ms | 158 ms | 1,065 ms | 4,340 ms | 109 (152 s) |
| async3 | + perf2 (1bd820dc), saved-ID index, nav mesh 'async' | 20.69 | 44.3 ms | 62 ms | 68.8 ms | 352 ms | 0 |
| wharf5 | + anim_clock (27fd8f44), the tile-and-part release model, 'async' by default | 22.65 | 41.6 ms | 47.7 ms | 63.2 ms | 357 ms | 0 |

## What was ours and is fixed

- **Saved-ID lookups (84 ms a tick).** Every tick, the UI replay's fleet receipt asked `pilot_reverse` about each of the 20
  fleet ships. Each call walked the whole identity table: 4,194,304 entries, 64 MB. The table now builds a sorted index
  of (saved, runtime) pairs when it is sealed (`lockstep_world_identity.h`), so a lookup is a binary search. The 20
  lookups now take 0.2-0.5 ms a tick (`rp_fleet_us` 223 us mean in async3).
- **Nav helper builds inside ticks (141 s of the run).** With 'sync', X4's interior nav mesh builds ran inside the gate's
  join. Builds of the wharf station took 0.4-14.8 s each. With 'async' (`lockstep_nav_mesh.h`), the build's snapshot (the
  gather, at most 0.3 ms) runs inside the join T. The rest runs on X4's cache thread, and the result is published at the
  join T+K, with K from a deterministic estimate (`native_gate_nav_mesh_model`). Queued rebuilds of the same station are
  merged, and a merged rebuild builds only the tiles near the members' boxes. With 'async', 114 builds ran with 0 stalls.
  Coalescing turned the station's 135 rebuilds into 5. 'async' is the session default from 4418307f on.
  The release model's first fit (100 ms + 70 ms a tile, the wharf only) put another station's first helper 28 s after its
  0.6 s build: a player docked there before it and could not walk. The built-in model is now 150 ms + 1 ms a tile + 70 us
  a tile and part, at 150% (fitted to 136 builds of the wharf and the rooms station). In wharf5 that meant 156 builds, K p50
  8 ticks, and 2 releases that waited on one client, 0.16 s together. Every client agrees on what a build reads: in a
  raw dump of 48 builds (parts2), every float lane of the 5,096 copied entries was equal between the clients.

## What is left (async3, averages over 6,600 ticks, sampler 61,883 step samples)

The median simulation step is 40 ms. MoveWorker's pathing kick (0xef461a, the `ReleaseSemaphore` call the gate's serial
pathing hooks in `path_release`) takes 22.5 ms of it:

| part | ms a tick | what |
|---|---|---|
| join pre | 4.7 | of which the Gravidar publish takes 4.5 |
| join wait | 10.0 | the pathing pass itself, run serially (its jobs 8.0) |
| join post | 7.8 | the SPLINE/STEER phase drain 6.2, the path stamping 1.6 |

The rest of the step: universe_update 9.9 ms, UI 5.9 ms (the probe 1.4), positional_move 3.5, render_cameras 2.7,
zone_move 2.4, ai_director 2.0, physics and Jolt 1.4.

The remaining spikes are about 50 alternating ticks of ~345 ms while the fleet approaches. All of that time is in
`sum_post_routes_us`, the SPLINE_PHASE drain (`scw_phase_drain`, `lockstep_spline_calc_watch.h`). Over the 60 ticks to
2,580 the drain averaged 49 ms a tick. In the drain, the main thread waits until X4's single calculator thread has
emptied both of its queues: spline route requests, and the steering model's async dock path jobs (0xecc6f0). Each dock
path job sweeps a query sphere through the world and searches the nav graph, at up to three radii. Twenty ships that
want a dock make such a job every few ticks.

## The route drain: proposal (not built)

The nav mesh pattern does not carry over directly. A nav build reads the world only in its gather, which copies
everything by value, so the rest can run while the world moves. A dock path job reads the live world (physics queries
and the nav graph) for its whole length. Running it while the next frame moves the world would make its result depend
on timing. The drain exists for exactly that reason (laptop hunt kg5, 19 Nov).

What keeps the phase's guarantee (every client computes a job from the same world) and still takes the spikes off a
single tick:

1. **A drain with a job budget.** At each phase point, the drain runs at most N jobs, counted (a count, never a time).
   The rest stay queued, in their FIFO order, for the next phase point: the pre-release phase of the next pass, or the
   next tick's post-join phase. Every client runs the same jobs at the same phase point against the same world, so
   the results and the ticks they are consumed in stay equal. This depends on the queue's order being equal on every
   client. It should be, because the serial pathing makes the pushes in pass order, but the order must be checked
   first by hashing the queue's job keys at each phase point. Cost: a dock path arrives some ticks later when many
   ships want one at once. The ships already retry and test +0x58 at every step, so nothing waits on it.
2. **Measure first.** The drain already counts jobs (`scw_phase_jobs`, `scw_steer_calls`) and its longest drain
   (`max_us`). Add jobs per drain and microseconds per job, split into route and steer, to TRAVEL_DETERMINISM. That
   sets N: with ~15 ms a job, N = 3 keeps the drain near 45 ms.
3. **Later, more workers.** Run the drain's jobs on several threads at the phase point, with the world frozen and the
   publishing in queue order. This needs proof that 0xecc6f0 and 0x108cc00 are safe to run concurrently (shared caches
   in the nav graph search), which has not been checked.

The other two items, the serial pathing wait (10 ms) and the Gravidar publish inside the kick (4.5 ms), are the
serialisation that the gate's determinism needs. Overlapping them with the frame is a larger change.

## The route drain measured (27 Nov, run q1b)

The take as above (wlapse to tick 7,240, a pair on one PC) with `native_gate_route_queue_watch={1,7300}`
(`lockstep_spline_calc_watch.h`): a ROUTE_QUEUE row for each phase point that found work, and a ROUTE_JOB row for each
job. The watch costs nothing measurable: 22.58 ticks/s, step p50 41.9 ms, p90 47.0, p99 64.8, max 361 (wharf5: 22.65,
41.6, 47.7, 63.2, 357). In sync to the end (the one-tick mismatches at 4,257 and 4,260 that every wharf take since sync1
shows), the four census captures equal.

**The queues' order is the same on both clients.** 4,239 phase points found work (4,198 after the join, 41 before the
release). At every one of them the two deques had the same lengths and order hashes (routes by portable key and index,
steering jobs by their inputs), the calculator held a job of the same queue, the drain ran the same jobs in the same
order and left the same. All 7,181 jobs ran at the same phase point with the same key on both clients.

**The spikes are single jobs, not many.** 289 routes (p50 74 us, max 8.7 ms) and 6,892 steering path jobs: p50 30 us,
p90 51 us, p99 0.53 ms, but 56 of them took 200 to 306 ms each, 15.0 s of the take, and those 56 are the 56 ticks whose
drain took more than 50 ms. 55 of those drains ran that one job alone (one ran it and one quick job). 54 of the 56 have the radius 7.95 m (one ship class; the other
two 23.0 m, at 1,493 and 1,495), a distance of 170 to 830 m between their points, and come every other tick in three
bursts (2,491-2,533, 2,613-2,649, 2,998-3,022): one ship asking for its dock path again and again.

Why 300 ms: the job's nav graph search (0x108cc00, its A* loop 0x108f2a0) stops after a wall-clock limit. Its loop reads
QueryPerformanceCounter at every step (0x108f4ab) and gives up when the elapsed time times 1/frequency passes its limit
argument (0x108f4dd, `ja 0x108f9c8`): the result is then -1.0, no path. The steering job passes 0.1 s (0x2cbe6e8) and
searches at up to three radii (r, r/2, r/3) while they fail: three times 100 ms. Every caller of 0x108cc00 passes a
limit: 0.1 s the steering job, the route calculator 0xec0cb0 through 0xebdd10, 0x536530, 0x579520 and 0x8b2a90; 0.01 s
0xa32ff0.

So a per-phase-point job budget cannot take these spikes off a tick: a phase point that runs one such job takes 300 ms.
And the limit is a determinism hazard of its own: in q1b both clients timed out alike, but a search that ends near
100 ms finds a path on a faster PC and none on a slower one (or on a busier moment of the same PC).

## Nav graph searches measured (27 Nov, runs nw1, nt1, ng1)

`native_gate_nav_search='observe'` with `native_gate_nav_search_watch` (`lockstep_nav_search.h`): X4's clock as in stock,
and a NAV_SEARCH row a search with its caller, its steps (the nodes its A* loop took), how it ended and whether it found a
path. Three scenes, two clients each, all in sync; every search off the frame thread (the calculator's) had the same steps
and outcome on both clients.

| scene | searches | found | found steps p50 / p99 / max | no path (graph exhausted), steps max | stock 0.1 s time-outs, steps |
|---|---|---|---|---|---|
| wharf take (wlapse to 7,240) | 8,419 | 1,874 | 0 / 241 / 1,044 | 6,541, 43,787 | 4: 176,131-189,583 (c1), 181,206-187,075 (c2) |
| Terran battle at Mars (`terran`) | 1,138 | 1,020 | 0 / 314 / 1,044 | 118, 8,154 | 0 |
| Envoy battle 22 v 22 (`big`) | 971 | 591 | 0 / 54 / 209 | 380, 14,008 | 0 |

By caller (largest found): 0x8b2a90 1,044 (the same 93 searches in both Mars scenes); the dock path job 43 at r, 505 at
r/2, none at r/3; the route calculator 53; 0x536530 6; 0xa32ff0 (0.01 s) 31; 0x579520 none seen. A search takes about
two steps a microsecond on this PC. The four time-outs (the dock paths of a ship of radius 23 m at 1,493 and 1,495) stopped
after a different number of nodes on each client (176,131 against 182,663 for the same search): the clock, not the graph,
ended them. In this take the 7.95 m ship's 56 three-radius time-outs of q1b did not come: these runs differ from one
another (not between their clients), so a take's spikes come and go from run to run.

## The fix: the nav graph search by a count of its steps (`native_gate_nav_search='steps'`)

`lockstep_nav_search.h`: the search's two counter reads (its start, 0x108f44b, and every step, 0x108f4ab) go to the
gate (their `call [rip+disp32]` points at slots on the gate's page). At the start the thread's step count is reset and its
budget set from the search's limit: 100,000 steps a second of limit, 10,000 for the 0.1 s callers, 1,000 for 0xa32ff0's
0.01 s. Each step answers "no time passed" within the budget and "an age past any limit" beyond it, so X4's own
comparison gives up after the same number of nodes on every PC; nothing else in the loop reads the counter. No search that
found a path in the measured scenes needed more than 1,044 steps; the ones the budget stops end with no path in stock too
(graph exhausted after up to 43,787 steps, or stopped by the clock after ~180,000). The route drain itself is unchanged
(the queues already agree, see above).

The proofs on the merged release line (contrib/ferrite-p2-all f96fdedd), 27 Nov, one pair on one PC:

| run | nav search | ticks/s | step p50 | p90 | p99 | max | steps > 100 ms | drain per tick (mean, p99, max) | in sync |
|---|---|---|---|---|---|---|---|---|---|
| bw0 | stock | 19.01 | 48.3 ms | 67.2 | 76.4 | 293 | 18 | 5.7 ms, 20.2 ms, 203 ms | yes, census equal |
| aw2 | steps | 20.07 | 47.8 ms | 60.2 | 66.9 | 273 | 6 | 3.6 ms mean (TRAVEL) | yes, census equal |
| bw1 | stock (observe), both watches, digest parts | 17.18 | 53.4 ms | 73.1 | 81.9 | 364 | 27 | 6.5 ms, 21.0 ms, 306 ms (17 ticks over 100 ms) | yes, census equal |
| aw4 | steps, both watches, digest parts | 18.28 | 52.0 ms | 65.8 | 77.8 | 456 | 15 | 3.8 ms, 13.8 ms, 21.6 ms (none over 50 ms) | yes, census equal |
| aw3 | steps, digest parts | 19.17 | 50.1 ms | 62.1 | 69.8 | 427 | 9 | (no rows) | yes, census equal |

bw1 and aw4 differ in the nav search mode alone: bw1's 21 stock time-outs (four at r, seventeen at r/2, 160,000 to 180,000
steps each) made 17 drains of about 300 ms; with 'steps' the longest drain of aw4 took 21.6 ms and its longest dock path
job 18.2 ms. The steering jobs took 42.7 s in bw1 and 25.0 s in aw4. The largest steps of aw3 and aw4 (390-456 ms) came
with no drain cost (0-15 ms of route drain in their ticks): they lie outside the route drain, as bw0's and aw2's do.

The largest steps of both (1,229, 1,937, 2,877: 230-290 ms) lie outside the simulation's step (sim_us 40-50 ms there)
and are the same in both; the dock path time-outs at 1,493 and 1,495 (240 ms steps in bw0) are gone in aw2. In aw2 the
budget stopped 4,199 searches; the observe run nw1 had exactly 4,199 searches above 10,000 steps, none of which found a
path (33.6 s of search there; all searches of aw2 together took 48 million steps, about 23 s, against 76 million in nw1). The Terran battle at Mars with 'steps' (at1) was in sync to 3,460 with the
searches equal on both clients; the release check's satellite with two players and 'steps' passed (15 of 15, census at
seven ticks equal).

Of the four wharf takes with 'steps' (aw1 to aw4) three were in sync to the end with all census captures equal. One, with
both watches (aw1), parted at 2,245 (74 ticks, then again from about 3,600): two Terran
fighters of the sector's patrol (0x6ee6d with three of its parts, 0x6f0fd) differ in health and motion in the census at
3,600. Every nav search and every route calculator queue and job was the same on both clients until 4,298, after the split:
the split did not come through the searches. With the same configuration aw4 stayed in sync, and in
aw1 the census's record diff names health and motion of the fighters (health of their parts): a split of their own, not
of the route drain.
