# World wait RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/world_wait_rng.h`. Newest last.

## 2026-10-27: the scoped experiment
The world wait trace showed that a saved Wait's restore draws its duration from the loading thread's natural RNG
word, which differs between processes. The experiment puts a seed into that word for the duration of X4's one
Reattach call, for the Waits of the trace's manifest only, and puts the caller's word back afterwards. The seed is
made of the domain, the saved script version, the owner's saved ID, the script name's hash, the Wait's index and
the saved time's text hash, mixed with the bounds and the four words of the save's SHA-256.

Every condition is checked again just before the write: the Wait read again is unchanged, the phase is boot
phase 2 on the UI thread with the load flags set, the TLS word is the one read before and is writable, and the
selection was not used before. Any failure refuses the write and records why (refusal bits). Only a normal return
is cleaned up; an exception through X4's call is not supported, so the scope keeps a resident event in a TLS slot,
never a stack address. No global RNG synchronization is claimed.

The time text of the manifest is read the way X4's own decimal reader does (digits times 10, fraction digits
scaled by 0.1), so the bits equal the saved value X4 reads.

## 2026-10-27: the observe policy
A manifest of schema 2 (prefix `WAIT_POLICY_2;`) names a policy per Wait: `intervene` (seeded) or `observe`.
Observe bypasses every guard, write and counter and only counts the Wait, so one manifest can compare a natural
and a seeded restore in the same run.

## 2026-10-28: the FindComponent experiment builds on it
The scoped FindComponent RNG experiment reuses the manifest (a fixed third-Wait policy) and registers a
foreign-active check: a Wait restored while that experiment's scope is open is refused as nested.

## 2026-10-29: superseded
The load-time AI Wait RNG (ai_wait_rng.h) keys every restore by owner, script position and saved time, not only
chosen ones. It refuses to arm while this experiment is configured.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
