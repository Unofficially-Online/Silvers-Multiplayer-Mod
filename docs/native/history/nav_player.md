# Player navigation upkeep: history

The module: `determinism/navigation/nav_player.h` (before the move `lockstep_nav_player.h`). Newest last.

## 2026-10-29: the player's upkeep went around the nav wrapper
The player controller's slot 33 (`PlayerController::vfunc33`) takes its Agent branch while the autopilot runs and
does the occupied ship's navigation upkeep by a direct call of `NavigationController::vfunc33` (the image's only
direct call of it; the time is its own argument, kept in `xmm7`). The nav module wraps only the NavigationController
vtable entry, so for the player's controller the probe-init switch neither pinned nor reset the obstacle-probe
deadline (Agent `+0xac0`, which the Agent constructor drew unkeyed while loading, so per client), the cadence counters
skipped it, and the cadence watch logged no row for its ship. Highway flight tests parted on one client only, as
discrete alternatives at ticks 212, 342 and 382, while the autopiloted player braked for the battle ships: a periodic
player refresh whose phase was per client and mattered only when an obstacle was near.

The module points the player controller's slot entry at a wrapper (data only, no thunk; a compare-and-swap from the
original, so it and the player observer exclude each other). On the MoveWorker in admitted frames it brackets the
original as nav brackets NavigationController upkeep: `nav_cadence_enter` before (the probe and parameter deadline
initialization when armed; with the probe initialization alone the player's parameter deadline kept its loading
value, 8.28 against 8.66 s) and `nav_cadence_leave` after (counted as 'other', a row when the ship is watched), plus
one NAV_CADENCE_ROW per state change of the player controller itself (id 0, saved = its ship's portable key) when the
ship is not watched.

Only calls that take the Agent branch are bracketed. Under manual flight slot 33 never reaches the nav upkeep, and
nothing reads the probe deadline (its only reader runs while `+0x3e8` is set); the call passes through, counted as
`manual=`.

## 2026-11-01: parked controls take the Agent branch too
The Agent branch is the authority test inside slot 33, the same test `PlayerController::GetTransform` (Agent banks)
and a second function make: the autopilot flag; or flight control clear, assist on (the controller's slot 49 with
argument 0, which slot 33 also calls at its start) and no highway; or the ship's `+0xd1` clear. Until 1 Nov only the
autopilot flag was tested here. At a fight start from a script, the parked controls (flight control 0, the steering
model flying the occupied ship) took the Agent branch without the autopilot, so every upkeep call passed through
unbracketed (`manual=277` of 277), the parameter refresh deadline kept its loading value, and each client rebuilt the
occupied ship's flight parameters on its own ticks (one keyed 'far' draw in its ship scope: 226/277/312 on one
client, 246/299/332 on the other); the ship parted in velocity the tick after a build only one client made.

Now each admitted call evaluates that test before the original, in X4's order (the assist call only with flight
control clear), and brackets every Agent-branch call; `parked=` counts those without the autopilot flag. An
unreadable flag or ship (which X4's test would dereference) fails the module (stop reason 95). Every other call
passes straight through.

The status says which random word the upkeep's 'far' draw used: `scoped` = inside a ship's actor_all umbrella (keyed
per tick and ship), `unscoped` = the frame's shared word; `drawn` = calls after which the current word had moved.

The pins: the prologue through `movaps xmm7,xmm1`, the authority test (autopilot branch, flight control, assist slot,
highway, `+0xd1`) and the direct call. Every gate tick re-checks the entry and the pins (stop reason 95, the nav
cadence's); the stop restores by compare-and-swap and leaves a foreign value in place.

## 2026-12-02: both X4 builds
The compared code bytes come from the build table for the running build (`X4EXPECT`).
