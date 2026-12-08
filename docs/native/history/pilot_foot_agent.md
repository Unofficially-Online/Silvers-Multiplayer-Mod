# Foot agent: history

What was found, and why the code is the way it is. The module: `players/on_foot/pilot_foot_agent.h`, a part of the
foot bodies' room change (`pilot_foot_body.h`). Newest last.

## 5 Dec 2026: player 2's guide figure stood still

In a rooms test with the players apart, player 2's guide figure (X4's NPC walk to a transporter) stood still at a
station player 1 was not at; with both players there it walked. The crowd watch
(`diagnostics/watches/crowd_watch.h`) showed the crowd stepped with the step's dt, the agent inside its first polygon
with a path of 20 polygons and a velocity of 1.15 m/s, and X4's own moveAlongSurface, asked again with the update's
inputs, moving it. Yet the update's corridor move was
handed an npos at the corridor's own place (y 64.99: a player's feet) and so never moved. Someone wrote the agent's
npos between the integration and the corridor move of each step: player 2.

## What X4 does (9.00, pinned)

- A walking player is an agent of the crowd of the walkable room it stands in (Entity +0x420: its index; -1 none), so
  the station's people walk round it. U::Player's own update (Player vtable slot 674, 0x7113e0; the gate runs it for
  every slot's player in its scope, `player_timer.h`) keeps it there: at 0x71325d, with the index >= 0, it finds the
  player's walkable (0x75b5f0(player, &out, 1)), that walkable's nav helper (0x75b300), and writes the player's place
  (feet: minus its capsule, 0xd82750) into the agent at that index (0x1086e60: npos = place). With the index < 0 it
  asks for one (Entity vtable slot 938, 0x55e0a0: dtCrowd::addAgent in that walkable's crowd, the entity's ID as the
  agent's user data, agent +0x200).
- X4 moves the index along with the player: ConnectTo's Entity vtable slot 624 (0x553660), when the old and the new
  parent lie in different walkables, takes the agent out of the old crowd (0x55deb0 -> 0x10869d0: the agent off, the
  index -1) and asks for one in the new (slot 938).
- A slot's player changes rooms by the gate's own upward pointer (`pilot_foot_body.h` pfbody_walk_to, the
  transporter, the teleports, the seats), never by ConnectTo. So its index stayed the one it got in the walkable it
  first stood in: its cockpit's ship. Walking out onto the dock, its Move then wrote its feet into whatever agent of
  the dock's crowd had that index.
- At a station where player 1 is, the station's people fill the first indices and one of them was dragged along with
  player 2, unnoticed. Where player 1 is not, X4 makes no station people (md/npc_instantiation.xml runs for player 1's
  sector), and index 0 was the first agent added there: player 2's own figure, held at player 2's feet for as long as
  player 2 stood on that dock.

## The fix

Before each Move of a slot's player (in its scope, on the UI thread, on every client at the same point of the frame),
the agent at its index in the crowd of the walkable it now stands in must be its own (active, user data = its ID).
When it is not, the gate does what ConnectTo would have done: the agent it had is taken out of the crowd it was added
to (X4's 0x10869d0 on that walkable's helper, found by its runtime ID as 0x75b300 finds one, and only when the agent
there is still the player's), and the index becomes -1. X4's own Move then asks for an agent in the new crowd. Only
reads of simulation state and X4's own routines: the same on every client.

The helper lookup walks X4's NavMeshCache map (global 0x6cf21f8; lock +0xa0; map head +0xd0, root at head +8; node
+8 left, +0x10 right, +0x20 key, +0x28 helper) under the cache's lock, exactly as 0x75b300 does.

Status (the bodies row): `agent=installed/checks/kept/stale/foreign/removed/none/faults`. Stale: the index named no
agent of the player's in its walkable's crowd. Foreign: it named another entity's. Removed: its old agent taken out.
None: no walkable or no helper where it stands.
