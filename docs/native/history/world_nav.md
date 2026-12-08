# World nav: history

What the census reads of a ship's navigation state, and why it reads it this way. The module:
`src/native/engine/session/world_nav.h`. Oldest first.

## The enriched navigation fields (28 Oct 2026)

Added with the census schema `WORLD_IMPORTED_2`, which hashes a ship's navigation timing and its owned pending state.
In X4 9.00 the two 16-byte pending entries are the agent's `+0xed0` and `+0xee0`, not storage the controller owns.
`0xea2a20` selects an entry through controller `+0x50`; `0xea35e0` resolves its leading runtime ID and may post events;
`0xe8f250` maintains the second word. The capture calls none of X4's getters: it only reads memory.

The links are checked before anything is read: the object's controller at `+0x200` with the NavigationController
vtable, the controller's owner, and the agent's banks (`+0xad0`), parameters (`+0xe10`), commands (`+0x6e0`) and
pending entries (`+0xed0`) at their fixed places after the agent, and the agent's owner back at the object. The two
global pathing-state buffer indices (read and write) must be 0 and 1 in some order.

A runtime ID in a pending entry or a bank is hashed as its portable ID; one that has none makes the capture fail
(`nav_pending_reference_unknown`), so a census never hashes a process-local number.

## Two reads, not a lock

The snapshot is taken twice, each time between two link reads, and kept only when both are equal. That detects a
change seen during the read. It does not hold X4's own lifetime lock and cannot rule out a change and change back
between the reads.

## The packed layout

Only named fields are packed, never struct padding, as little-endian bytes in a versioned layout: 79 timing bytes,
190 motion bytes and 99 raw bytes. The older schema is packed elsewhere.

## Shared with the Linux gate (2 Dec 2026)

When one gate served both X4 builds, the Linux gate (`linux/gate_world.h`) kept its own reads but took the
snapshot type, the reference resolution and the packing from here, so both gates hash the same bytes.
