# Registry origin: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry_origin.h` (before the move `lockstep_registry_origin.h`).

## 2026-10-27: the immutable first covered AI-family entry

Only the first covered AI-family entry of a pending ship is noted. All its metadata is local evidence, never a
deterministic identity, and the original first kind, tick, order and thread are kept. The note is made under
`registry_lock` exactly when the immutable pending entry is allocated; a failed or unknown first attempt is published
as such and never retried.

What a note records, each with a read bit: the object's type; the exec state from the context (`context+0x130`, when
the hook did not pass one) and its PC (`exec+0x18`); the context's PC (`+0x140`); the context's entity
(`+0x120`), its runtime ID (`+8`) and how many parent hops (`+0x70`, at most 16) lead from it to the object; the AI
script's name and hash; the thread's view selector (TLS record `+0x314`) and game time (`+0x300`); the thread's RNG
word (TLS record `+0x318`) before, and after when the scope closes. For a ranged interrupt the caller is checked by
the interrupt origin reader; for the AI path the caller must be AIDirector::Move's script call (return `0x106e3fb`)
with the interrupt origin hooks owned.

## 2026-10-27: scopes are bounded and counted

A scope is admitted only while the registry has a pending ship, the session is active and the boot phase is 3. The
open count, its peak and the count left open at the stop are kept; more open scopes than pending entries, a second
leave, a leave out of order, more than 16 notes or a missing read count as failures.

## 2026-10-28: close on the native unwind

The hooks' `__finally` calls the abort path when X4's original throws. The scope itself is still live in its owning
wrapper's finally, so only its resident note pointers and own bookkeeping are used: native context, RNG and event
memory may already be dead and are not sampled on this path. The thread's last error is saved and restored.

The stop does not wait under native locks: a STOP crossing an open original is recorded as incomplete even when that
original later publishes its exit, and the storage stays resident.
