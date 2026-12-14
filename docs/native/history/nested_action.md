# Nested action: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/nested_action.h`.
Newest last.

## 2026-10-27: actions inside fixture interrupts

The interrupt trace showed which instruction of a fixture actor's script drew differently, but an instruction can run
nested actions through the separate MD and general ExecState loop (not the AI interrupt instruction helper).
ExecState_Run calls every action node through one call (`call [vtable+0x18]`, return 0xb58ca9); a 16-byte
compare-and-swap at 0xb58ca0 turns it into a call to our thunk. Under a registered fixture interrupt step each action
gets a row: program shape, position, type, action, chance, owner type, flags and RNG words. The program shape is a
hash of the node types, never an address; X4's program does not change while it runs, so every action type of the
bounded vector is read. Context tags and explicit parents keep the scopes of the two loops apart. Read-only: the
original action runs exactly once.

The same week the NPC lifecycle, speech, trigger, provenance and pilot observers were added as parts of this chain.
The world action observer can wrap it through a callback, published once by its own configuration; it receives the
chain and calls it exactly once.

## 2026-10-28: unwind, keyed scopes, the boot anchor

An exception passing through an action closes its row. The per-script RNG and the boot RNG anchor experiment took
their entries here.

## 2026-10-30: never fatal

Failures are counted faults (`interrupt_faults.h`); a full table counts as dropped.

## 2026-12-02: both X4 builds

The call site maps to the hotfix build through the build table.
