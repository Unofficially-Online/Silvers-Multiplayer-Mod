# Timed sweep: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/timed_sweep.h`. Newest last.

## 2026-12-07: what X4 does (9.00, read in the binary)
A U::Object keeps an InfluenceList at +0x3d8: timed entries keyed by kind and ID. Region influence fields
(InfluenceField slot 8), hits (ApplyHit) and a stance set add to it through Object slot 793. It is read through
Object slots 1026..1046: by Ship::Move and Ship slots 93/95, Weapon::Move, Weapon::Fire, the script event handler's
OnWeaponActivated, Player slot 624 and AreObjectEnginesDisabledByStanceOnly; and by what a client draws: the
weapon's draw (Weapon slots 693/695 -> slot 1041) and the engine glow (EngineGlowValueSource slot 5, kind 0x16).

Every read first calls the sweep (0xa213a0). When the list's next sweep time (+0x40) is not after the calling
thread's game time (TLS +0x300), it deletes every entry whose slot 12 answers "expired" at that time and sets the
next sweep to that time + 5 s. Between two sweeps a read still finds an expired entry. So whichever read comes first
after the sweep fell due decides when it runs, and from there the object's whole schedule.

The render reads, in every drawn frame, what this client sees, at the step's game time, after the step's
simulation. A client that draws the object sweeps at T_N; one that does not sweeps at the simulation's next read,
T_M. Their next sweeps are T_N + 5 and T_M + 5, and a simulation read between them (Weapon::Fire, Ship::Move)
finds an expired entry on one client and not on the other: a latent split of the world.

## 2026-12-07: the fix
The sweep's entry is hooked (its first three instructions moved to a trampoline). A call whose sweep is due in a
client's own scope (the render pass, a camera event, the UI's Move, a presentation scope, a view call, a cache build
on the stack, X4's main thread) returns without sweeping; the read goes on and may see an expired entry (display
only: a glow or a weapon's look, until the simulation's next read). A replayed action's dispatch and every other
thread are the simulation's. Every sweep then happens at a simulation read, the same on every client.

The list cannot grow without bound: slot 793 builds a new list from the influence's own and stores it whole, one
entry per kind and ID. Calls that are not due (most of them) take X4's own path at once, without the scope test.

Pinned: the entry's first 0x28 bytes and the bytes from +0x2d to +0x48 (the compare of +0x40 with TLS +0x300 and
its jump). The call between the two ranges moved in the hotfix, so it is not pinned.

The status hash runs over every simulation sweep's tick, the time it read and the next time it set: two clients
agree on it only when they swept the same lists at the same steps.
