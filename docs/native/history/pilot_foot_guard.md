# Pilot foot guard: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/replay/pilot_foot_guard.h`. Newest last.

## Why GetUp is claimed, not refused

The docked menu's Get Up button calls X4's `GetUp` export. That export is one entry of the UI guard's inventory, in
the flight group. Refusing it would leave a seated player unable to stand from the menu; letting it run would stand
the player up on one client only. So the module claims the entry (docs/LOCKSTEP-REGISTRY.txt section 3): on the
seated player's own client, in a local phase, the call becomes the GET_UP key in this tick's stock record, and the
menu is told it worked. Every client applies the key at the apply tick.

X4's own key path for GET_UP (the GET_UP case at 0x71bd80 of U::Player's action handler 0x71bac0) posts the same
GetUpEvent as the export, so a recorded key gives the same result as the button on every client (see pilot_foot's
history).

## Players 2..N

With native_gate_pilot_foot_slots, client k's button while slot k sits in its ship becomes slot k's GET_UP in its
record. It is consumed at the apply tick inside slot k's scope; X4's GetUp export and the action handler (0x71bac0)
never run for it.

## Who refuses when the claim does not apply

Outside the live window, for an unseated player, or for slots the claim does not cover: when the guard's flight group
is armed, the guard refuses with its own row and info line. When the flight group is not armed, the claim still
refuses by itself: a claimed entry is installed whatever groups are armed, so nothing ever runs on one client alone.
