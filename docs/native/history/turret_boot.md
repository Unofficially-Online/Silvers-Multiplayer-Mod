# Turret boot: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/random/turret_boot.h` (before the move `lockstep_turret_boot.h`). Newest last.

## 4-5 Dec: a destroyer parted in a busy save

In a busy long save played by two clients at 150 ms with the players far apart, the destroyer escorting player 1's
ship parted in the census's timing domain (its navigation parameter deadline `+0xd0`, 0.7 s apart from tick 43) in
most runs. The ship-scope draw watch named the cause: inside the keyed ship scopes of player 1's ship, the destroyer
and a corvette in the same zone, one client made the weapon-mode update's draw a tick before the other from tick 32
on (the all-ship scope's draw sets apart from tick 32 in every run, also in the one that stayed in step by luck), and
each such draw moved the scope's keyed word for the navigation 'far' draw after it. The object watch showed why: at
tick 1 every turret's next update time (`+0x360`) already differed between the clients by a few hundredths of a
second (the load's time + 1 + a draw).

## What X4 does (9.00, read in the image)

A ship's update (Container::Move `0x41a430` at `0x41a88a`, Defensible's `0x4ce370`) runs `0x4f0bc0`, which walks up
to 25 of the ship's class-7 children (turrets, weapons) and, for each whose kind the ship's current mode allows, calls
the weapon-mode update `0x4ef380` at `0x4f0d7b` (the image's only call of it). That update returns at once while the
turret's next time `+0x360` lies ahead; otherwise it sets `+0x360 = now + 1 + FloatState(the thread's word, 0.5)`
(`0x4ef3ef`) and picks by the turret's mode. `+0x360` is not in the save. Seven ShipMedium/ShipLarge moves run before
the first admitted step, outside any keyed scope (the medium and large ship scope counted native=7 in every run, on
both clients): there each turret got its next time from that client's own word.

## The fix

The call at `0x4f0d7b` goes to this module (an absolute jump on its own page near the image, data only). While the
session is active and no step was admitted yet (`boot_phase` below 3, or no step issued), the update is skipped and
counted (`skipped=`): the turret keeps the next time it was built with, the same on every client, and its first update
comes in an admitted step inside its ship's keyed scope. Every other call runs X4's update as it is (`run=`;
`foreign=` counts those off the simulation thread, expected 0). The caller's loop advances its iterator and the
manager's cursor after the call either way.

Pins (they refuse the arming): the site's X4 call and the ten bytes before it (`mov rcx,[rbx+0x6b0]; mov rdx,rdi`).
Installed before the snapshot load by a compare-and-swap of the call; every gate tick checks the site (stop 257, why
`site_lost`); the stop restores the call by compare-and-swap. `tboot_installed` is set before the site is written, so a
call that reaches the trampoline already decides.

Open: a hot joiner's turrets (their next times are not in the join package either, before or after this module); the
Linux gate has no twin.
