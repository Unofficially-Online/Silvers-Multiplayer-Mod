# Nav cadence: history

The module: `determinism/navigation/nav_cadence.h` (before the move `lockstep_nav_cadence.h`). Newest last.

## 2026-10-29: the refresh cadence followed the camera
`U::NavigationController::vfunc33` (a ship's navigation upkeep, called through the vtable entry the nav module wraps
and directly from PlayerController's own slot 33) schedules two refreshes by the distance to the camera:
- parameters (controller `+0xd0`, when `+0xd8` is set): after the parameter build, the distance
  (GetCachedDistanceSqToCamera's core: the cutscene camera, else the universe's camera): below 1 km next = now; below
  5 km now + 0.5 + FloatState(TLS random word, 0.5); else now + 1 + FloatState(TLS random word, 1);
- obstacle probes (the probe block's `+0x3e0`, when `+0x3e8`): the same three intervals; the probes are ray casts
  through the zone scene whose results the steering reads.
So which ships refresh in which frame, and how many draws the thread's word takes, depend on the local camera: two
clients with different cameras (each following its own ship) diverge. A fixed choice removes the camera input; the
distance is still computed (it only fills the camera's own cache) but ignored:
- 'far': every refresh takes the 1-2 s interval (the choice X4 already makes for every ship more than 5 km from the
  camera); its draw is the same single FloatState call, keyed per fixture by `native_gate_nav_rng` and otherwise taken
  from the per-frame seeded word in walk order;
- 'every': every refresh is due the next frame without a draw (the choice for ships within 1 km); free of random draws
  but it costs a parameter build and a probe set per ship per frame;
- 'observe': patches nothing and only counts.
The sites are four 2-byte branches, each rewritten by a compare-and-swap of its aligned 16 bytes (the sites are not
2-byte aligned). Both scheduling blocks are pinned (SHA-256 with the original branches); every gate tick re-checks
sites and pins (stop reason 95); the stop restores and never overwrites a foreign value. Counting comes from the nav
module's wrapper: per admitted frame, fixture controllers and others apart, the calls and, for each block, the
refreshes and their interval class (now / 0.5-1 s / 1-2 s). The player's own controller is patched but not counted.

## 2026-10-29: state rows
Fixture controllers, and ships whose saved ID is watched (`gate.nav_cadence_watch`, up to 128 with the world-hash
watch list), log a NAV_CADENCE_ROW on every change of their enables, deadlines, ship attention, main physics body and
zone physics scene. The probe block is the pathing Agent's avoidance block: the PathingManager's registration stores
the Agent at controller `+0x40` and Agent `+0x6e0` at `+0x48`, so the probe enable is Agent `+0xac8`.
`Agent::UpdateAvoidance` (from the flight behaviour's orders and behaviours) sets it from the flight behaviour (Agent
`+0xf10`), so rows also carry that behaviour's vtable RVA and its two avoidance flags.

## 2026-10-29: probe deadlines from loading
The pathing Agent's constructor sets the obstacle-probe deadline (Agent `+0xac0`) to now + 0.5 + FloatState(TLS
word), and the upkeep rewrites it only while avoidance (`+0x3e8`) is on. Ships loaded with the save got theirs from
unkeyed draws during loading, so each client started with its own deadlines: one ship had different deadline bits on
the two clients at its first call (tick 32) and ran its first obstacle probe at tick 53 on one and 48 on the other,
after avoidance turned on at 33 on both; its motion diverged by the capture at 60 with identical nav timing fields.
With `native_gate_nav_probe_init`, before each admitted upkeep call: avoidance off, the deadline is pinned to the
frame's time minus one step, so the first call with avoidance on probes at once (with the keyed draw) on every
client, whatever an earlier or newly constructed Agent stored; avoidance on at the first call per portable ID (an
insert-only table of IDs), the deadline is set the same way. X4 keeps an old deadline across an off/on change and may
wait for it; here a re-enabled probe runs at once.

## 2026-10-29: parameter deadlines from loading
The parameter refresh deadline also kept its loading-time value, and `native_gate_nav_initial_refresh` re-bases it
for fixture actors only. For the player's controller (through nav_player): 8.28 s on client 1 and 8.66 s on client 2
at tick 1, so its parameter builds ran on other ticks from the first on (100 of 600 rows apart; another run parted at
ticks 202 and 226). Same rules as the probe init (`native_gate_nav_params_init`, its own insert-only table).
Unmapped ships are pinned while off and left alone while on.

Only loading-time deadlines are re-based: saved ships and ships created while loading (created tick 0). A ship
created in an admitted frame got its deadline from that frame's own scheduling and is left alone (`params_created=`):
in a test where 80 ships spawned at tick 15, forcing their first parameter build at their first upkeep parted 12 of
them in motion by the tick-60 digest, with equal draw sets, event order and rows, while the run without this rule
passed 600 ticks.

## 2026-10-30: the Linux gate (now frozen) got its own sites and hook and shares the deadline initialization.
## 2026-10-30 and 2026-12-03: "minus one step" follows the tick rate and, later, the session speed (SETA).
## Since: a session default ('far', probe init, params init).
