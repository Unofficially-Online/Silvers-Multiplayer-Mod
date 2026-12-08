# Swarm seed: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/swarm_seed.h`. Newest last.

## 17 Nov: found with every zone at high attention

Two clients agreed in every digest part for 1,083 ticks, then a station's `fight.attack.object.station` entered its
'Station Attacked' handler on one client only: the station's radar scan (40 km) took a new contact at 99.6% of its
bound on that client alone. The contact was one of eight swarm missiles (`missile_gen_s_swarm_01_mk1_macro`) a ship
of another zone had fired at tick 780. The scan probe (native_gate_gravidar_posts_probe with the missile's created ID)
had the same missile 33 m apart on the two clients at tick 1083, and 340 m apart four seconds after its launch in
another run. The motion watch of two of the missiles (native_gate_motion_watch takes created IDs) showed where it
starts: both clients hold the same state in the launch frame, and from the next frame on the flight model's target
(the missile's place in its formation) is 58 m and 39 m apart, by a vector that then stays the same for every tick.
The frame's shared random word was equal on both clients at every tick and a missile draws nothing from it there: it
is not a random draw the gate could key.

## The mechanism (X4 9.00, static)

U::Missile::Shoot gives a swarm a U::Path::RandomizedFormationShape (vtable `0x2c4fe30`, built at `0x60750c`). Its
slot 6, `0xe9d680` (this, out transform, -, member index, time), answers a member's offset:

    seed = (index + 1) * this;                    0xe9d686 inc r9; 0xe9d689 imul r9, rcx
    s = pcg(seed); period = 0.5 s + low32(s) * 2^-33 s; seed = s * floor(time / period);
    offset = size (this+0x20) * three further pcg values in [-1, 1)

The seed is the shape object's address, so every client (and every run) places the members of one swarm elsewhere,
and with them where each missile flies, what it meets and which radar sees it. A played session has the same hole
whenever swarm missiles fly at high attention, near a player.

## The fix

One byte: the REX prefix of that imul, `4c -> 4d`, makes it `imul r9, r9`: seed = (index + 1)^2. The rest of X4's
arithmetic is untouched: a member's offset still changes with its index and with the time, the same on every client.
What is lost: two swarms in the air at once now weave alike (the address was the only thing that told them apart).

Fail closed: the function is pinned (SHA-256 over all 0x14d bytes with the original prefix), the byte must be the
original (or ours); one interlocked byte write, restored on stop; a foreign value is never overwritten.

## Later

It went from opt-in to a session default (native_gate_swarm_seed = true). 2 Dec: moved onto the build table (X4P)
for the X4 hotfix of 2 Dec.
