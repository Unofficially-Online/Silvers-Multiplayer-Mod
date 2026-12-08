# Foot figure: history

What was found, and why the code is the way it is. The module: `players/on_foot/foot_figure.h`. Newest last.

## 17 Nov 2026: a player saw its own figure

The figures (tools/dev/native_gate_ui_replay.xml, cue Avatar) are simulation objects: every client has every player's,
its own included, 0.4 m behind where that player stands. A player saw its own all the same: another character in front
of it, following it, while it walked backward out of its ship; in the scripted pictures it filled the view inside the
cockpit. X4 has no figure for its own player on foot at all.

U::NPC's draw entry (NPC vtable 0x2b38a48, slot 693, 0x6bec90) queues the body (its call of
U::BodyClass::QueueRenderObjects 0x382a70 at 0x6bf405), then does the rest (its place for the views, its children).
The entry now points at a wrapper that marks the thread while the one NPC whose ID is this client's own figure is
drawn, and the body call points at a wrapper that queues nothing on a marked thread.

Only the body is left out. A first form skipped the whole routine: the figure's place as the views have it then stood
still, and the test op foot_meet, which steers by it, never arrived. The probe tells the ID when the cue has made the
figure (gate.foot_figure_own). Nothing of the simulation is read or written: the figure is where it was on every
client, and the other clients draw it.

## 27-28 Nov: the own figure in the own crosshair

In the rooms test player 2's click at the transporter opened no menu: its crosshair had named its own figure ("Talk"
with its panel), standing in front of it after the guide walk. Intermittent. X4 has no figure for its own player, so
nothing of it is in the player's pick.

The pick (pinned 9.00): the hover pick 0x717ed0 (every frame, the player's +0x6be0 record) and the click's pick
0x718d50 (+0x6c20) cast their rays with 0xbc4d0 (CastRayClosest; four calls: 0x718231 and its retry 0x71881b,
0x7190bf and its retry 0x71950a). Its fifteen arguments go on to XPhys::System_CastRay 0xbb5d0 as (a6, a7, a8,
a9..a15) and fill its XBodyFilter (vfunc 2, 0xbbb00) and XShapeFilter (0xbbcb0):

| Argument | Filter field | Stack at the call | Meaning |
|---|---|---|---|
| a7 | +0x10 | [rsp+0x30] | INCLUDE: only that component's bodies collide (with its relatives when a8 is set) |
| a10 | +0x28 | [rsp+0x48] | EXCLUDE: a body whose component is it does not collide |
| a11 | | [rsp+0x50] | with a10: the body filter also passes descendants, the shape filter every ancestor (room, station) |

On foot X4 excludes nothing (a10 = 0; a11 is 0 at the hover, 1 at the others). Each of the four stores of a10
(`mov [rsp+0x48],reg`: 0x71820a r15, 0x7187f7 r15, 0x719098 rsi, 0x7194e6 rsi; each inside one 16-byte block, which
the call at 0x7190bf is not; each after its a11 store) jumps to a stub on the module's own near page. The stub makes
the store; when X4 stored nothing and the cell holds the figure, it stores this client's own figure there and clears
a11, so exactly that component is excluded (with a11 set its room's and station's shapes would go too). r9 is free
there (the call's fourth argument, written after it, read by nothing before), and so are the flags. No call, no stack:
the stub runs in X4's frame.

The cell is the figure as a live U::NPC with the own ID, refreshed on the frame thread right before X4's picks run
(pilot_present's pick call). An exclude X4 set itself is left as it is (counted as kept). Every other client still
picks the figure (talks to it, it stands in the way) as before. Presentation only: the pick records are this client's
own (pilot_foot.h, interact); what a click ends in is replayed or refused as before.

Two forms came before this one (28 Nov): re-pointing the calls (the click's call crosses a 16-byte block: refused,
rolled back, and silent), then naming the figure in a7, the include (the picks met the figure alone and its relatives:
"Talk" on the own figure in every look down).

## 28 Nov: never silent

The first form's patch of the call at 0x7190bf was refused (it crosses a 16-byte block), the other three were rolled
back, and the arming still answered 1, so nothing told it apart. Now all four sites install or none, a refusal names
its reason and the site (status `why=reason@rva`), the whole arming is refused with it (the body is drawn again), and
the probe logs FOOT_FIGURE_REFUSED, which the station and action tests count as a stop.

Status (gate.foot_figure_status): `figure=installed/<own ID>/skipped/named/kept/refreshes/cell why=reason@rva`
(bodies not queued, picks that passed the figure, picks where X4 excluded something itself, cell refreshes, whether
the cell holds the figure now; `-@0` when the last arming was not refused).
