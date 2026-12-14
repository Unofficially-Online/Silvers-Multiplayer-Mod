# Pilot inputs: history

What was found, and why the code is the way it is. The module: `src/native/engine/players/input/pilot_inputs.h`
and its parts in `players/input/pilot_inputs/` (Lua surface `players/input/pilot_inputs/pilot_inputs_lua.h`). Newest last.

## The prototype: the Steering substitution (stop 91)

Each slot names one saved ship. On every client, at tick T, that ship is driven from its slot's record for T by
substituting only the value argument of the six velocity requests its own Steering model already makes: `0xe5d380`,
called from the six pinned `0xec7200` call sites (angular pitch/yaw/roll on solver `+0x12cd0`, linear x/y/z on solver
`+0x6a00`). The ship's own solver, limits, rounding, integration and publication are unchanged; no X4 call, order,
transform or timer is added. Unknown callers, other solvers and calls outside the window pass through with all four
arguments unchanged, once. The request entry and its thunk slot (2496/2528) are shared with the read-only request
observer; the two are exclusive. The entry's first bytes become `e9 rel32` to the thunk's dispatch.

In an admitted Steering call only the value (XMM1) can differ. The hot path for every other caller makes no shared
write. The trampoline stays resident, so a call that passed the test may finish after the restore; the restore never
waits for a call in flight, it records how many were open. Each substitution mixes the tick, the slot's saved ID, the
axis and the value's bits into the step's receipt (the `PILOT_1` row), so two clients can compare what they applied.

Capture samples the local PlayerController's processed input channels (`0x6c..0x71`) on the UI thread, after the
frame's input update, and never changes local input. With parked controls the device sampler (pilot_device) fills the
same channels from the OS device state. The soft target comes from X4's target manager (`0x6cf2210` `+0x40`, the
target's runtime ID at `+0x50`); an object without a saved ID sets the "target unmapped" mode bit.

The record (v1, 28 bytes, little endian): byte 0 the version, byte 1 the mode bits (assist, boost, travel, target
unmapped, native requests), bytes 2..3 the low 16 bits of the capture tick, bytes 4..17 seven int16 Q15 values (x y z
pitch yaw roll, then the throttle), byte 18 the buttons (low nibble, from X4's trigger bytes `0x38f0728..72b`), byte
19 zero, bytes 20..27 the saved ID of the soft target (0 if none or not a saved object). -32768 is not a valid Q15
value, so every client decodes the same integers. The flight limits are the Agent's `+0x340` block as the Steering
clamp reads them (forward `+24`, reverse lower bound `+2c`, x `+30`, y `+34`, angular axis 1 `+38`, axis 0 `+3c`,
axis 2 `+40`), read as eight floats from Agent `+0x364`; `+0x368` is not a limit the clamp reads. The target applies
the default control scheme with flight assist to the driven ship's own limits: linear x and y by the lateral limits, z
by the forward limit or the reverse limit's magnitude, angular axes 0/1/2 = pitch/yaw/roll; boost or travel force
full forward, as the scheme does. Single precision.

The script source is a deterministic test plan from (slot, tick) only: 120-tick segments of full forward, forward with
half yaw, half forward with half pitch, strafe with half roll, then neutral. Odd slots turn one way, even slots the
other.

A wire record is staged once: its capture tick (from its 16 low bits) plus the agreed delay gives its single apply
tick, which must still be ahead of every pass and inside the ring. The client's own records come back on the wire and
must be identical to what it proposed (echo_mismatch otherwise; a journal replay is exempt). The local ring keeps this
client's proposed records that are not applied yet, with their capture and apply ticks, for prediction.

Later piloting moved to X4's own path (pilot_native, then pilot_stock): a stock slot has no record of this kind and
no Steering substitution. Every slot of a session is a stock slot today.

## Resolving a slot's ship

Saved IDs map one way only: the single runtime ID with that saved ID (0 for none or several); after the seal from the
sorted index, before it by a walk of the table (world_identity_reverse). A ship's own flight is its controller (object
`+0x200`, pointing back at `+0x28`), that controller's Agent (`+0x40`, pointing back at `+0xef0`) and the Agent's
solver (`+0xf80`). The resolve records where it stopped, for the slots' status.

## Parking local controls

The mod holds one share of X4's control deactivation count (`0x2f4b7e4`), exactly as X4's UI views do (`0x3060e0`:
count + 1, then `0xd9cc30`). While any share is held, `0xd9cc30` keeps the PlayerController's input contexts (SPACE 8,
SHIP 0xf, FLIGHT 0x10, requester 6) unrequested, so the SPACE context callback `0xd88710` drops flight control
(`0x2f4b828` = 0) and queues the Steering model (`0xd9c250`). Nothing hands motion back to the PlayerController until
the last share is gone. Menus and the map add and remove their own shares on top (a UI hold: tolerated and reported).
The resume paths `0xab1c40` / `0xab2600` and ActivatePlayerControls only clear the DeactivatePlayerControls flag
(`0x38f0a51`) and its share, which the mod does not use. Every pass checks flight control and the authority predicate
`0xd8dd50`: only a pass in which the PlayerController would move the ship fails closed. A lost share (count 0) is
taken again at once. The release gives back only our share: a UI that still holds its own keeps controls parked.

While a menu, the map or another view holds controls, keys belong to that UI: the record is neutral (no steering,
strafe or roll; the throttle setpoint held; flight assist on) and no device is sampled. With native controls the
stock channels are captured; on the slot whose ship is the PlayerController's ship, the stock scheme's own requests
(autoroll, roll limits) replace q0..q5 (mode bit 0x10); under a UI hold steering, strafe and buttons are neutral and
the throttle stays as the stock setpoint leaves it.

## 5 Dec: the requests byte is turned first

With a share held, `0xd9cc30` withdraws the PlayerController's requests (through `0x1252850`, a no-op for a request
that is not there) only when its byte `0x2f4b829` says they are requested. Another slot's seat in its own scope (the
slot's store holds that byte and the count) runs X4's take of control, whose `0xd9cdb0` asks for the same three
contexts in this process's input object while the byte this client restores says "no request". The refresh then left
them standing, and the SPACE callback turned flight control on in the next input update. Seen in a continued game with
player 1 at a gunner post of its ship (no SPACE requests of its own): slot 2's seat at take-1 asked for them, the take
found the byte 0 and take+1 failed closed with flight control 1 (stop 155, authority_lost), in every run, also with the
take moved. So the byte is set first and the refresh withdraws whatever requests of requester 6 stand, as for a share
taken with them requested.

## 1 Nov: absent slots (hot join)

A slot the session config names absent (never slot 1) has nobody at it: its rows are the relay's stand-ins, which
carry no record. Until its handover it is neutral on every client: no record is required or accepted, no control,
action or claim is its own, its ship stays as the identity plan set it up (not seated, no body, no presentation, no
prediction, not watched for death, its guns not leased, its hits X4's own). HANDOVER(k, H), applied at the same tick on
every client and on the joiner in its catch-up, makes it a normal slot: its ship is enrolled at H (its player built at
H-2 and seated at H-1, as at take-2 / take-1), its own client proposes from H on and its records are required from
H+delay. H lies at least PILOT_HANDOVER_LEAD ticks after the tick that applies it, so every client builds the player
at H-2. ABORT(k) after that: the relay placed it in the row now-1-lookahead, and its rows are stand-ins again from
there, its records stop (the seat stays, neutral); before its build the enrollment is undone. A missing record of any
slot that is not absent at that tick still stops (91, 155, 161).

Rejoinable slots: slots present from the start that the relay may drop and a later join may take again. They are in
the absent mask with their rows their own from tick 0 (enrolled at 0, seated at take-1 like every slot); the relay's
drop is an ABORT in the first row the slot did not report, and a later HANDOVER makes it a client again.

The join's state provider carries the absent slots' state as text, `1|mask|from,until,enroll|...` for slots 2..8
(-1 for none); a joiner restores the session's at T, an earlier join's handover included.

## Dropped slots (protocol 5)

The relay drops a client stalled past its stall limit, and from the first permit whose mask names slot k its blobs are
empty. The adaptive module notes the proposal tick c that permit carries, at the same tick on every client (the
permits are identical). From c on slot k's rows are no longer its own, so from c+delay it has no record and is silent,
as an absent slot after its ABORT: the seat stays, neutral (no record, no events, no view, no trigger; its ship keeps
its last command), it is still watched for death, its hits are X4's own. Slot 1 too: MD's player stays in every world,
idle, and the stock path's canonical update replays nothing for it. Rejoining a dropped slot (a handover into it) is
not built.

## 4 Nov: joining inside the window

A joiner whose first tick is past take-2 enters a running window: the records in flight at T, the parked controls,
the slots' players and seats were not in the join package, so such a join stopped (91, join_inside_window), and a join
whose save tick lay before the window (take-3 at the latest) ran the window's start with everyone. A later change added
the joiner's resume (pilot_join): armed by native_gate_join_in_window, the joiner rebuilds the window's state after
the slots' resolve at its first pass. Every join of a play session is inside the window (it starts at the window
start), so the play overlay sets native_gate_join_in_window = true whenever a game has open slots; without it a join
stops at the package check (lua_state:pilot_window:late). A measurement notes X4's control state at T's pass
(view counter, the contexts' request byte, flight control, the pathing authority's answer, this client's own take) on
the session and at a joiner's first pass, for the status rows. Two experiments sit beside it, set by no overlay:
slot k also taking the three double quaternions, and slot k taking chosen word groups that only slot 1 took.

A joiner before its handover shows the plain steps: no own-ship prediction, no render-only frames. A catching-up
joiner once drew other ships extrapolated at 60 fps from steps arriving at about 15 a second, which flashed.

## 16 Nov: a stock slot's ship docking or undocking

X4 moves a docking ship with its docking controller, which is no flight chain of the hull's own. The ship is still
the slot's: it is resolved by its identity, as a bare hull is, for as long as that controller is on it. A docked ship
without any controller afterwards is the seat's business (pilot_slots, pilot_foot).

## Bare hulls

A hull without a pilot (a stock start's own ship; the session tool makes the players' hulls so, so that no NPC takes
the seat when a person gets up) has no flight of its own to find until the slot's seat makes its PlayerController. A
stock slot whose hull has its saved identity but not that chain at its first resolve is resolved by the identity
alone, and stays so. A hull that had the chain and lost it stays unresolved.

## 27 Nov: a slot ship on a highway (stop 161)

A ship that rides a highway as traffic gets a HighwayShipController over its own controller (`0x5f0320`), which X4
keeps at `+0x80` until the ship leaves. The slot is resolved as 'highway' then, and the first tick and slot are
counted for the stop row.

## 4 Dec: a slot nobody is at is no view point

Until then every slot whose ship existed was a view point for the whole session, and a seated slot's room was inroom:
an open slot nobody had joined kept its start's surroundings at a player's attention on every PC, and so did a player
who had quit or was dropped, around wherever its ship went on flying, with a field store, a physics scene and bodies of
its own. X4 keeps high attention around its one player, who is always there; a slot nobody is at has no player, so
nothing is held for it. Slot 1 is always somebody's: X4's own player object is in every world, and the first view
point of the lists is its ship. A dropped slot is nobody's from the tick its records stop (the proposal tick its drop
carries, plus the delay: no client has passed that tick when the permit names the drop). An absent slot is somebody's
from PILOT_HANDOVER_LEAD ticks before its handover until its ABORT is applied; its player is built at H-2 and seated
at H-1, so its surroundings are up before that. Every input is session state that changes at the same tick on every
client; a joiner takes the absent slots' state at T with the session's attention levels. The switch has three
modes: off (every slot is somebody's), 'left' (only the dropped slots' rule), 'all' (both rules; the default).

## Early inputs

A wire record captured at c arrives with the permit for c+1+k (protocol 4 window k, 0 for protocol 3) and must be
staged before its apply tick c+delay. With native_gate_pilot_early (pilot_early) it is staged before that tick's
replay, so delay k+1 is enough. The delay may follow the step rate (pilot_early "follows"): pilot_delay is then that of
the record this step applies, a record captured now may have another, and a step may have none.

## The stop reason

A pilot failure stops with the code of the module that found it: 164 the UI replay, 226 the pilot chair of slots 2..N,
225 the NPC pilot at their seats, 222 X4's move of a slot's player on foot, 185 slot 1 on foot, 162 the presentation,
161 slots 2..N, 163 a slot ship's death, 155 stock piloting, 113 native controls, and 91 for every other.
