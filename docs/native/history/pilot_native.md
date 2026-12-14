# Pilot native: history

What was found, and why the code is the way it is. The module: `src/native/engine/players/input/pilot_native.h`
and its parts in `players/input/pilot_native/`. Newest last.

## Native controls (stop 113, capture source 'native')

The first way to give the capture X4's own input processing back. It needs the parked pilot (suppress_local) and
reuses its symmetric transition: at start-3 every client takes its deactivation share (the SPACE callback `0xd88710`
drops flight control `0x2f4b828` and queues the Steering model); at start-2 this module installs and releases the
share. The PlayerController's input contexts come back and X4's own input processing (cursor and direct mouse
steering, joystick and pad axes, throttle axis and keys, the user's bindings) fills the processed channels that the
capture reads, while flight control stays 0. Every inlined authority test (PlayerController vfunc 6/7/10/22/33/34/50/
52/53, `0xd9c250`, `0xd9c590`, `0xd8a310`, `0xd9c050`) keeps choosing the Agent, and only the Steering substitution of
pilot_inputs moves the slot ships.

The pieces (all inert until live, removed at stop+1 or on any stop):
1. authority: a 16-byte entry patch of `0xd8dd50` (`mov rax, imm64; jmp rax`, then `int3` to 16 bytes) to
   `pnat_authority`: 1 for the routed PlayerController, X4's predicate (re-stated) for any other controller.
2. routing: PlayerController vtable `0x2c39488` slots 6/7/10 (transform, velocity, acceleration; the per-frame sync at
   the end of `0xd95180`) point at routers that jump to the NavigationController base (`0xea5a70` / `0xea6280` /
   `0xea66c0`, the PlayerController's own Agent branch) for the routed controller, and to the original otherwise.
   The routers compare `rcx` with the routed controller and then jump, so every register and stack argument reaches
   the target unchanged.
3. SPACE: the context callback vector entry `0xd88710` is swapped for `pnat_space`: the input side only of
   `0xd88710` and of the tails of `0xd9c250` / `0xd9c590`, in X4's order (mouse steering save and restore, timers,
   channel zeroing, input `+0x9062` / `+0x9064`, `0xd9cc30`). Skipped: `0xd9c590` (model 0, transform adoption,
   environment event), `0xd9c250` (model 6, AbortPathOrder, reference order, stop-in-menu throttle), flight
   control = 1, FlightControlStarted / Stopped. The callback vector of the input object runs from `+0x10` to `+0x18`;
   the swapped entry is found again by value at every check and at the uninstall, since the vector may grow.
4. actions: entry patches of the three InputMapping dispatchers (actions `0x1255cd0`, states `0x1255dd0`, ranges
   `0x1255ee0`), re-stated exactly (equal range, successor before each call). Ids that change ship state are refused
   and logged; the stock handlers gated on flight control run inside a flight-control window (state 0xf full forward,
   range 4 throttle axis); handlers whose stock body also touches the occupied ship's engines (states 0xd/0xe/0x10,
   range 10 wheel, action 0x7b stop) run as input-only restatements. Refused fire inputs still set the record's trigger
   bits (0 primary, 2 secondary) for native_gate_pilot_fire.
5. cursor: a 16-byte entry patch of `0xd88a10` (cursor and direct mouse steering, gated on flight control): the stock
   body runs inside a flight-control window through a trampoline holding its first 18 bytes (position independent,
   pinned: `mov rax,rsp; mov [rax+8],rcx; push rbx; push rbp; push r14; sub rsp,0xa0`; no RIP-relative operand, no
   branch target; the body continues at `0xd88a22` with the stock frame). Outside a window the stock body runs with
   flight control 0 and zeroes the steering.
6. requests: the PlayerController's own velocity requests (`0xe5d380` on controller `+0x6db0` linear, `+0x13080`
   angular) are recorded and replaced by zero, so its private integration (`0xd93440`, whose trigger-object sweep runs
   on it) never follows local input. For the slot whose ship is the PlayerController's ship, the recorded requests
   (stock scheme: autoroll, roll limits, assist) are normalised by that ship's Agent limits into the record (mode bit
   0x10), which pilot_target maps back unchanged: angular 0/1/2 by limits 6/5/7, linear x by limit 3, y by 4, z by 0
   forward or by the magnitude of 2 in reverse. The check of every request (`pnat_request_owner`) is the hot path of
   every `0xe5d380` call, pathing workers included: plain reads only, and the routed controller is set last at the
   install and cleared first at the uninstall.

Every window and restatement requires flight control 0, no autopilot, no highway, the player's assist not suspended
(player `+0x6aad`) and no player activity (player `+0x6ab4`: travel, scan, long-range scan, SETA); otherwise it refuses
and the session stops (113). Per pass: patches intact, flight control 0, X4's predicate 1, assist 1, the same
controller and ship, no activity. The game option "stop ship in menus" (`0x2f4b9bf`) makes PlayerController vfunc33's
Agent branch zero the throttle setpoint on every update: local input only, so it is reported (stopship=1), not a stop;
the stock throttle then stays at zero. Only the MoveWorker installs, dispatches and restores (path_release, slots
3/4/6).

The re-stated predicate (`0xd8dd50`): autopilot, or no flight control with assist (vtable slot 49, argument 0) outside a
highway, or a ship whose `+0xd1` is clear. The player's flight assist not suspended and no activity means neither
`0xd88fe0` nor `0xd95180` reaches `0x710ad0` (engine reset) or `0x9fd330`.

## The restated handlers

- States 0xd ACCELERATE and 0xe DECELERATE: the key flag and the ramp base only. X4's press also resets the occupied
  ship's engine factors (`0x6d9c10` / `0x6d8960`).
- State 0x10 FULLREVERSE with flight control and no autopilot: the throttle step only (no autopilot stop, highway
  brake, stop-activity event or engine reset).
- Range 10 MOUSEWHEEL: the stock throttle step, its size from the config object's `+0x6c`, without feedback or engine
  reset.
- Action 0x7b STOP: throttle to zero, full stop, match speed off (no SETA cancel, autopilot stop, highway brake or
  boost and engine calls).

The InputMapping multimap is a red-black tree: header `+8` is the root, a node holds parent, left and right, its key at
`+0x20` and its handler at `+0x28`. The dispatchers' maps are at the map object `+0`, `+0x40` and `+0x80` (actions,
states, ranges). Equal range and successor are walked exactly as `0x1255cd0` / `0x1255dd0` / `0x1255ee0` walk them;
pilot_stock, pilot_death, cover_slots and md_fullscreen use the same walk.

Refused fire inputs reach the record as the stock trigger callback `0x7e8ef0` would set `0x38f0728` / `0x38f072a`, and
native_gate_pilot_fire fires from bit 0 on every client: primary = states 0x18/0x30 and ranges 0x11/0x13, secondary =
states 0x19/0x31 and ranges 0x12/0x14. They are cleared when SPACE leaves. A refused range is logged only at its edge
from rest to deflection; a refused state's release is counted, not logged.

## Stock mode (stop 155)

pilot_stock installs pieces 3 to 5 only, with flight control and the authority predicate stock: slot 1 flies with
X4's own path on every client from the recorded dispatch stream. With slots 2..N the authority patch goes in too: it
answers their controllers from their snapshots (pilot_slots). The vtable routers stay out.

Stock mode's own pin table (the Flight Started/Stopped posts, the response curve, the player handlers a replayed id may
reach, the controller getter) sits in this module because `pnat_use_image` fills pilot_stock's function table. Every
pin table stock piloting needs is checked once and cached: the probe asks early (gate.pilot_stock_pins), before other
modules patch X4, and gate.pilot_stock's arming later reuses that answer. A refusal names the table and the RVA of its
first failing pin.

At stop+1 the controls go back through X4's own path: a share is taken again (X4's SPACE callback leaves SPACE), and it
is released in the next pass, when `0xd9c590` takes over.

## 11 Nov: pause, save and load refused

One client must not pause, save or load. In a live test the PAUSE key stopped the pressing client's gate at once
(reason 3) and the session stood still for everyone, since a client that was there from the start is not droppable.
PAUSE, QUICKSAVE, QUICKLOAD and the save and load menus are refused while live.

## The pass schedule and the restore order

`pnat_pass` became the one place where every slot module's per-pass work runs, in a fixed order: a slot ship's death
first (before the pieces rely on it), the UI replay, the presentation of this client's own slot, the slots' bodies (off
before the release, on after the seats), X4's moves of a player on foot (before the walking checks would call it a
moved slot), slots on foot, the slots' seats, stock aim and view from the first pass. `pnat_restore` undoes them in
the order their dependencies need: the UI replay first (its adapter needs the seats), the HUD's display scope, the own
throttle, the aim entry, the presentation (its scope needs the seats), the walking call site, the bodies (off their
rooms before the seats go), a player that X4 connected (the cameras back, taken off by X4's own call, never set to
NULL behind X4), the seats (they use the authority patch), then every module whose call site shares the near page or
the same restore point.

## The changed= why text

When stock_controller_changed stops a session, the why text says what was found: X4's PlayerController (none, the one
held, another), its ship, the input object, and whether the pass knew the slot dead, walking or in a suit.
