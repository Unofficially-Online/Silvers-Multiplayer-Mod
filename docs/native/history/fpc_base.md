# FPC base: history

What was found, and why the code is the way it is. The module: `players/camera/fpc_base.h`. Newest last.

## 1 Dec 2026: player 1's entity where each client's camera stood

In a four-player capital-ship capture (and the same cause in another kill test's split), a fighter's attack run
(aiscripts/fight.attack.object.fighter.xml -> interrupt.npc.usecases.xml NPCUseCase_AttackRun_Small) signals the
player `npc_usecase` while the player is within chatter range (`this.distanceto.{player.entity}`). Client 2 alone did
at tick 3,522 and started a bridge use case (md/npc_usecases.xml, 17 runtime IDs more than the other clients: split at
3,523). In rows of that AI frame the NPC, its ship, player 1's ship and its zone were equal on every client; player 1's
published local pose in its room (view cache +0x28, both banks) was (0.000, 9.506, -31.947) on client 1 and
(-89.776, 213.945, -808.014) on client 2. 1,954 of 1,988 fighter frames in 3,000..6,600 saw it more than a metre apart.

What X4 does (9.00, pinned; a hardware write watch on those blocks, two clients): the only writer of player 1's
published pose, on every client, is X4's publication outside any client-local scope (U::Component::BuildCache
0x3d4a80 -> Positional vfunc 648 0x7461c0 -> U::FirstPersonController's pose 0xd81ec0, store at 0xd82010). That pose is
the FPC's base pose +0x2a0 (translation; rows +0x2b0..+0x2d0) composed with its own movement pose. The base is a copy:
0xd83220(fpc) copies the universe camera's pose (universe +0x3d0: +0x590..+0x5cf, then its movement controller's slot 6
over it; no camera controller: the identity). It is called from the FPC's first update (0xd7ceaf), from its update
while 0xd7d2e0 holds (0xd813be) and from a view switch (0x9fa1db). The universe camera is each client's own: client 1's
is player 1's, client k's sits at slot k's seat or orbits slot k's ship in the external view. On client 2 player 1's
base changed outside any scope about once a tick from tick ~361 (the orbit of its external camera). So the player's
entity, which the simulation's distances, ranges and attention-free checks read through the published caches, stood
where each client's camera stood.

Fix: 0xd83220's entry (`sub rsp,0x28` and the rip-relative load of the universe, re-issued on a trampoline of a private
near page, then 0xd8322b). For the canonical player's FirstPersonController while the player sits at its seat (its
parent, as the simulation has it, is its ship or the ship's cockpit room), the base is the seat's UI anchor in that
room instead: 0x75d110(ship, out, room, &control position), what X4's own cockpit camera holds for its seated player
(the UIAnchorCameraMovementController made at the seat; see pilot_eye), so the same pose on every client whatever its
camera does. Inside a presentation scope the player's parent and control position are slot k's for the scope's length;
the canonical ones are taken (pilot_present). The simulation random word is held around the call.

## 3 Dec: players 2..N

Seen in a three-player internet game over the relay, split at 10,805 for good. Slot k's player gets a
FirstPersonController of its own at its first stand-up (pilot_foot_slots `pfslot_stand`) and keeps it in every seat
after (X4 keeps one FPC per player). In a seat with its body in the world tree (pilot_foot_body), X4's per-object driver
0x748120 (Positional::Move) runs that controller's vfunc 33 (0xd81340) every tick outside any scope, and 0xd7d2e0 asks
the universe's player there, player 1, who sits: so 0xd813be copied this client's camera into slot k's base every
tick, and the first rule (the canonical controller only) passed it to X4's copy. In that game `original=` grew by one a
tick from 8,203 (slot 3 in its suit after its first stand-up) and by two from 8,843 (slot 2 too), on all three clients
alike. Client 1's camera sat at player 1's cockpit seat, clients 2 and 3 at their own slots' suits: slot 3's player,
the origin of its aim-assist cone (pilot_aim `paim_cone`, folded into the pilot receipt's PFIRE_1 part), stood
elsewhere on client 1. Slot 3 held a target from 10,803 to 10,835 in its suit: cone cosine 0.8936 on client 1, 0.8946
on clients 2 and 3, PFIRE_1 apart at 10,805 and every other part of the digest equal.

Fix: for a controller that is slot k's player's (its movement controller, or the one its stand-up made) at its seat
(seated, not walking, its parent the seat's ship, room or the ship's cockpit room), its base is the seat's UI anchor,
0x75d110(ship, out, parent, slot k's control position), else of the seat's own target where the ship answers none (an L
or XL bridge: `pfslot_seat_lookup`, as the eye and the stand-up's seed ask it). Off its seat (walking: its base is not
read then), at a seat neither answers, or after a fault, slot k's base stays as it is. A slot's controller never gets
this client's camera; the same simulation state answers the same seat on every client.

Anything else goes to X4's copy unchanged: a controller of no player, and the canonical player on foot or at a seat
0x75d110 does not find for its ship (a bridge: its base still follows the local camera there; open).

Cost: player 1's entity stays at its seat in an external view (stock X4 moves it with the camera there); the camera
itself, its view and the HUD are untouched. Fail closed: the entry and the seat function are pinned and checked at the
arm, the hook every gate tick (lost: stop reason 247), and restored at the stop.

## 7 Dec: player 1's map larger than the screen in travel

In a hand test player 1's whole map UI was drawn larger than the screen, its side bars off the edges, for as long as
its ship flew in travel mode. X4 moves a seated player's head with the camera's CockpitHead link (up to 2 cm back in
travel) and an effect's shake with a Shaking link. Stock: 0xd83220 puts both into the FPC's base, so the eye moves, and
the UI's camera (U::Camera::UICameraBridge, vtable 0x2bae138; slot 2 0x9784f0 its place, slot 3 0x978750 its turn)
takes every such link's pose off again, so the UI stays. With the base at the seat the eye no longer moves, and what
the UI's camera takes off moved the UI instead: 2 cm nearer to a UI some 35 cm away, 1.06 times its size about the
screen's centre. Players 2..N have the same cure in their scope (pilot_walk_camera); client 1 has no scope.

Fix: slot 49 (the pose) of those two classes' virtual tables (head 0x988af0, shake 0x989310). Asked by the UI's camera
(return addresses 0x978699 and 0x9789ed) while the canonical player's base is the seat, its control position is one,
and the picture is its camera's in the cockpit (camera mode +0x868 = 0): X4's function runs as always (it carries the
head's state), and its pose is left out. Every other caller, an external view, a player on foot, 'observe' and X4's own
copy get X4's answer. Presentation only; a pin that does not hold leaves it off (`ui=0`). The two bridge functions are
pinned by bytes with no address in them (`mov rdi,[rax+0x188]` ... `call rdi`), the same in every build.

The map watch's diagnostic rows read (and zero) what the UI's camera got of those links: calls, the largest move
(micrometres) and turn (microradians), and the largest move left out.

Status FPC_BASE: `installed= on= mode= calls= p1= seated= original= slots= slot_seated= slot_target= kept= why=
ui=armed/kept/now/max` (slots: calls for a slot's controller; slot_target: of those seated, by the seat's own target;
kept: left as they were; ui: poses left out, the last and the largest movement the UI would have had, micrometres).

Other modules pin 0xd83220 (the foot slots, the walk and seat cameras, armed earlier and asked again at a UI reload):
`fpcb_pin_hash` shows them X4's own bytes, the entry's five stock bytes in place of the jump; the same for the
camera's head functions under head_own's hooks.
