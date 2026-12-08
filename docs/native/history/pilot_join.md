# Pilot join: history

What was found, and why the code is the way it is. The module: `src/native/engine/players/slots/pilot_join.h`; its
Lua calls are in `players/slots/pilot_join/pilot_join_lua.h`, its per-slot modules' part in `pilot_join_modules.h`. The design is in
reports/LOCKSTEP-JOIN-IN-WINDOW-20261104.txt (stages W1..W3, steps R1..R6). Newest last.

## 4 Nov: bodies off around a join save (W3 part 1)

X4 loads only a save with exactly one player (UniverseClass::Import `0x8dca31`). With the cockpit bodies connected
(pilot_foot_body) every player 2..N is a saved player component of its seat's room. So a join save at T is armed on
every client of the session, savers or not: taking a body off changes the tree, and a client that skipped it would
part. The body guard takes every body off in T's pass, as for a get-up, on the UI thread where a slot's scope can open
(the frame thread's join boundary cannot: it stopped with park_scope). The bodies come back PFBODY_SETTLE ticks later
the same way. X4's save after step T then holds the real player only.

## 4 Nov: what the joiner needs (pilot_players, pilot_state)

- pilot_players: per seated slot, the ID ranges of its steps, and for every slot a construct or seat step allocated,
  the session's runtime ID (generation << 25 | slot), its created identity and creation tick. The IDs must come back
  in allocation order; the joiner replays them through the hot join's allocator (join_ids_replay) around the rebuild.
- pilot_state: named blobs, each the raw bytes of a table of this build (both sides run the same build; the package's
  build pins say so). Ring entries only for apply ticks after T. All-zero blobs are written as `0`.
- Pointers never travel. A seat's store holds X4's control banks (the image-base regions of virtual_players); the
  region marked pointer (the environment zone that `0xd95180` compares) travels as the zone's portable ID. The
  session's raw pointer once crashed the joiner in `0xd9a478`.
- The loaded ship already has its PlayerController, so the seat adopts it and only the construct's IDs are replayed;
  the session's own controller allocation stays an unused slot on the joiner (set mode never hands a slot out twice).
- R5 (the per-slot modules: death records, leased guns, the UI replay's sections and order aliases, hit claims in
  flight) lives in pilot_join_modules; what is not carried refuses before anything changes.

## 5 Nov: the rebuilt player's and controllers' own values

- A rebuilt player starts three of its fields at their defaults: `+0x6a08` (a flag at `+0x6a0c`), and the two times
  `+0x6e48` / `+0x6e50` (-1.0 on a new player). They are carried as values and written after the seat.
- A load recreates each PlayerController from its saved movement element without many of its own values. Equal on the
  session's two clients but different on a joiner: the times `+0xc0/+0xd0/+0xe8` and their flags (the load's game
  time on a joiner), `+0x58`, `+0x2b8`, `+0x2f8`, `+0x3a8`, three doubles `+0x3b8/+0x3f0/+0x5c8`, the cached rows
  `+0x220..+0x278`, and the double positions `+0x448..+0x4a0`, `+0x550..+0x578`, `+0x5f0..+0x618` (text precision
  after a load). Not carried: the listener ID `+0x18` (the runtime ID registry owns it) and the counters and indices
  `+0x670`, `+0x718`, `+0x788`.
- The current transform (`+0x60` position, `+0x70/+0x80/+0x90` rows) and its copy `+0x100..+0x13f` were added: the
  joiner held the load's exact rows where the session's carry 2^-24 residues, and step T+1 moved them into the
  previous rows, so they were the load's again. A ship 580 m from slot 1's axis-aligned ship showed it. Also the last
  update's time `+0xf0` (T on the session, -1 on the joiner), `+0x1c0/+0x1c8`, and `+0x3e8`; step T+1 had set the
  elapsed times back to one step's dt on the joiner (0.05 against 31.70 and 16.95).
- `+0x438`, `+0x540`, `+0x5e0` are -0.0 on the session and +0.0 after a load.
- A third transform copy `+0x320..+0x35f`, three double quaternions (`+0x428`, `+0x530`, `+0x5d0`: the session's
  with their history's residues, (0,0,0,1) after a load, the source of the rows' 2^-24), the step's dt `+0x3c0`,
  `+0x3f8..+0x408`, the vector `+0x410..+0x420`, `+0x4d8/+0x4e0`, and four factors `+0x6f8..+0x710` (0.8, 0.8,
  0.2, 0.8 on the session, -1 after a load). Not the container `+0x2b0..+0x318` (four heap entries on the session,
  empty after a load).
- Slot 1's controller (X4's own, loaded with its containers) then equals the session's after T+1. A slot k's
  controller, made by the rebuild with empty containers, runs a first update in T+1 that builds them; with all the
  words above its transforms came out 4 km from the session's (without them: ULPs). So those words go to slot 1 only.

## 6 Nov: experiments for slot k

The window's fixture race started from slot 2's ship a few ULPs off at T+1, and the fixture ships' avoidance saw it.
Of the slot-1-only words the three quaternions are the ULP candidates (the 4 km came with all words together).
native_gate_join_slotk_quats lets them through for slot k; native_gate_join_slotk_words (a mask of six groups) the
others. With the quaternions, slot 2's rotation was equal after T+1, its position and velocity still ULPs apart.

## 7-10 Nov

- The object code counter is held over the resume (join_code_hold): the session made what follows before T.
- A session whose only present slot is 1 rebuilds no slot: the resume still makes the slots' near page (the body kill
  stub lives there), installs the slots' frame hook (else hook_lost), and latches the canonical player from the
  singleton as take-2 does (else singleton_changed at the first check).
- native_gate_pilot_first_stores: every slot's first store, absent slots too, is carried, so a late seat or respawn on
  the joiner starts from the block every session client took.
- A joiner adopts a slot's ship that was built after the load (pjoin_m5_adopt_ships) before R1 seats in it.

## 24-27 Nov: chair and helm

The save holds the seat's chair and the ship's NPC pilot state, so the rebuild runs with the chair and helm holds on:
no chair post, no signal.

## 5-7 Dec: posts and walking

A slot at a secondary control post at T takes no controller there, so only the construct's IDs are replayed. Slot 1 at
a post or walking at T: X4's player was loaded there, and the resume starts slot 1 at its post or walking as take+1
does (pilot_native), installing the native layer on the stock slot's ship.

## The per-slot modules' state (pilot_join_modules, step R5)

Carried from the saver in frame T to the joiner in its first pass at T+1, after R1-R4:
- m5, one blob: each slot's death record (states, counts, ticks, runtime IDs), the death module's seat counters, each
  slot's window runtime ID, each slot's leased guns by runtime ID with their group and last trigger, the UI replay's
  order queue aliases and every slot's applied creates (runtime IDs, the same on every client), and for the checks
  the modules' arming, the foot states and the missiles shooting;
- dh: slot 1's held keys (released at a respawn's seat);
- urK_I: the UI replay's staged sections with an apply tick after T, captured before T, in rows the joiner's catch-up
  does not carry;
- hrI: the hit claims staged for an apply tick after T, raw, so a deferred shooter claim keeps its deferred flag;
- hc: the consumed projectile keys.

The joiner binds each leased gun to its own object by runtime ID. The controller comes with the save: the joiner's own
lease at T+1 found every slot gun with its MindlessShootController already, and installed none. A gun that is gone or
whose controller is not a Mindless one refuses. Without the carried lease the joiner leased anew at T+1, and a gun
firing then would have waited on the joiner only.

10 Nov: a slot ship other than the window's (a respawn before T) was refused as slot_respawned. Now the joiner takes
the session's ID for that slot, as the death module's seat does on a session client, and resolves it before R1
rebuilds the slot's player in it; the joiner's objects sit at the session's runtime IDs (native_gate_join_ids).
Refused when no live object has that ID (slot_ship_missing) or it does not resolve (slot_ship_unresolved).

5 Dec (m5 version 2): secondary control posts. Slot 1 at a post at T (X4's own player, loaded at its post from the
save) and a slot k at one (seated without a controller) are carried. m5 holds each slot's post by name: a seated
slot's, or an unseated slot's pending first seat at a post. The joiner takes them as its pending first seats before R1,
so R1 seats a slot at its post untaken and an absent slot keeps its pending post for its handover seat; R3 starts slot 1
at its post as take+1 does.

6 Dec (m5 version 3): what a continued session's slots still start at (pilot_start) is carried too.
