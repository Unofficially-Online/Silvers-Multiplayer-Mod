# Transition identity: history

What was found, and why the code is the way it is. The module:
`src/native/engine/diagnostics/transitions/transition_identity.h`. The layout of X4's component registry as the
transition observers read it, and why they read it themselves.

## The registry slot (27 Oct 2026)

A runtime ID has two parts: the low 25 bits are the registry index plus one, bits 25..40 are a 16-bit generation.
The registry (the map pointer at `0x6cf1500`) keeps 32 block pointers at `+0x58`, each block holding 2^20 slots.
Slots come in buckets of three, 32 bytes each: three object pointers, then the 16-bit generations (slots 0 and 1
at `+0x18`, slot 2 in the low half of `+0x1c`), then a flag nibble per slot in the high half of `+0x1c`
(bit 16 + 4k). A slot is live when flag bits 1 and 4 are both set. `U::ComponentRegistry::Find` (`0xced70`,
184 bytes, pinned) applies the same rule.

The observers keep raw pointers to the player's ship, its controller and agent between callbacks. A saved ID alone
does not prove that the pointer is still that ship: the slot may have been freed and given to a new object. So the
check reads the slot, requires it live, with the generation of the ID, holding exactly this object, and the object's
own ID at `+0x8` equal to the full runtime ID. Find ignores the high bits of the ID; this check does not, so a
matching 16-bit generation with other high bits is refused.

## Two reads, no lease

The slot is read twice and the two copies must be equal. That refuses a slot that changed during the read. It does
not hold the object alive: the comment in the source said so, and every status row of the observers carries
`atomic_lease=0` to say it again.

## Test against the real Find

The test builds registry pages in its own memory, runs X4's real Find code from the pinned image on them (when the
image is present), and checks that the guard and Find agree on every lane, page and generation case, including
the three flag bits taken away one at a time and a changed generation.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
