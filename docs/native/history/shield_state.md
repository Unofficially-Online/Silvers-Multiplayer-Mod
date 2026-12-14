# Shield state: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/physics/shield_state.h` (before the move `lockstep_state.h`). Newest last.

## 27 Oct: the refresh at a test boundary

The stored shield state is read without calling a lazy recharge getter, which can write. The field layout is pinned
by the executable and ShieldRechargeSource. X4's getter writes value = max and time = 0 only once the recharge is
complete and the requested time is not ahead of the thread's simulation clock. For the actor reads that cache is
materialised at a shared boundary first: GetShieldPercent (`0x51f5b0`) at the thread's game time (TLS `+0x300`),
then the stored state is read.

## 30 Oct: canonical shields in the census

GetShieldPercent `0x51f5b0` -> `0x79ddb0` (through the thunk `0x7c5f0c`) reads value (group `+0x68`), time (`+0x70`)
and the recharge source (`+0x78`, the ShieldRechargeSource at `+0x90`): max (slot 1, `0x790950`), delay (slot 2,
`0x790990` -> `0x791660`) and rate (slot 3, `0x7909b0` -> `0x7916d0`), all from the group's own fields. Once the
recharge is complete at the read time it writes value = max and time = 0. Every reader does this: a client's UI
that shows a ship's shield bar rewrites the state on that client alone, at the first frame the shield is full (three
ships and their weapons in slot 1's sector: the health hash differed from tick 331 to 380 on client 1 only, and was
the same without view scenes). Both forms read and recharge alike from then on (a full shield reads max, damage reads
it first), so the capture hashes the state a read at the capture time would leave: value = max, time = 0 when full,
else the stored fields. The getters are reproduced, nothing of X4 is called and nothing is written. Pins: the read
and the three getters, the source's slots 1..3; checked when armed.

## 6 Nov: an already-full shield

An already-full shield is canonical too: the lazily computed value is the maximum whatever the changed time, and the
first hit overwrites that time, so it carries no state. Docked ships' shield groups built full kept the changed time
each client's load stamped (the load time on the session, T on a joiner); the census told them apart. An already
canonical full shield is not counted as a rewrite, and a NaN value is kept out. The Linux gate shares
`shield_full_at` and reads its own layout.
