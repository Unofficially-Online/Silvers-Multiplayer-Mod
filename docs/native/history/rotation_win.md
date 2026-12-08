# Rotation import (Windows): history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/float/rotation_win.h` (before the move `lockstep_rotation_win.h`).

## 2026-10-28: the saved Euler import

A saved Agent's movement holds a rotation as Euler attributes (degrees). While the save loads, X4 turns it into the
3x3 rotation rows of the Agent's pathing state with its own sine and cosine code, which differs between the Windows
and Linux builds by a few ulp. The import hooks that conversion and writes rows computed by `portable_rotation.c`
(integer code, IEEE binary32 bit patterns) instead, so both builds load the same bits.

Two call sites are rewritten (each a 16-byte word written by one 128-bit compare-and-swap, `-mcx16`):
- the call of `GameClass::Load` (`0x9ee7a0`) inside `Modules::Ep1` slot 1 (`0xab1100` + 0x982, the word at
  `0xab1a80`, rel32 at +3): into a jump slot on the thunk page, so the module brackets the one native Load;
- the tail jump at `0x47f828` (word `0x47f820`, rel32 at +9) into the rotation reader `0x49cbb0`: into a forwarder
  that calls `rotation_tail_run(basis, xml, agent, movement)`. Only its two callers inside the Agent load function
  `0xe86bb0` (returns `0xe86d18`, role 0, and `0xe87101`, role 1: the two pathing state banks) are imported; other
  callers pass through and are counted as foreign.
The basis is `agent + 0xae0 + selector * 0x1a0`, the bank 16 bytes before it, and the nine words at bank
`+0x10 + row * 16 + column * 4`. The selector is the pathing state buffer index (`0x38f4ee4`, the other bank's
`0x2f4b6f4`), 0 or 1, and the two must differ.

## 2026-10-28: who may write, and when

Every write is guarded under one lock: the process-owned boot binding (image, thunk page, options, start, slot,
port, token, initial state digest, manifest) is the same as at configuration; the host is the same GameClient
(global `0x6cf1520`, vtable `0x2c8abd0`, slot 1 `0x122b360`) in the same VBI table slot (one of 17); its module
(`+0x2a0`, Ep1 vtable `0x2bbf580` or start-menu vtable `0x2bbf528`, slot 1 `0xab1100` / `0xac4120`, state `+0x70`)
is the one loaded; the pathing manager's load flag (`+0x89`) is set and its reader count (`+0x40`) is zero; the
app state flag 4 (`0x6adf9fc`), which the pinned Load sets at `0x9ee7df` / `0x9ee801`, is up. The neighbouring
DWORD at `0x6adfa00` is the graphics adapter setting, not a flag.

Before the original reader runs, the module captures the XML node and the movement record and evaluates the nine
words; after it returns, it checks the guard and the capture again and replaces exactly the nine words, only if the
words the original wrote are still there. Nothing is rolled back: a fault or a foreign change is a world that must
not be published. A count of imported rotations per class and bank must equal the capability's counts; the first
gate frame checks them (`rotation_native_frame_ready`) and stops otherwise.

## 2026-10-28: patch state is kept honestly

Byte ownership and the operating system's outstanding work are separate: a failed protection restore or cache flush
stays pending and is retried at the restore, even when the compare-and-swap itself succeeded. A failed restore of
the read-execute protection never makes the temporary read-write-execute the new target.

## 2026-10-28: a UI reload

A fresh Lua state after a UI reload configures again: the module only acknowledges the same boot (reattach, read
only) and never resets a Load in progress or done.

## 2026-10-28: first-rejection evidence

An optional recorder (`rotation_rejection.h`, on with gate.portable_rotation_rejection_enable(1) before
configuration) keeps the first refusal: stage, predicate, operands. It is kept off the ordinary caller's stack
(a no-inline wrapper).

## 2026-11-06: dormant

The generator of the capability header and the contract tooling were removed with the port of the main line.
Since then no Lua code, session default or tool calls `gate.portable_rotation_config`; only the C tests run it.

## 2026-12-02: one gate for both X4 builds

Every address goes through the build table; vtables and callers are compared as mapped addresses.
