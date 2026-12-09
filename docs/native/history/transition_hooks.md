# Transition hooks: history

What was found, and why the code is the way it is. The module:
`src/native/engine/diagnostics/transitions/transition_hooks.h` (part of the transition observer). How the transition
observer hooks X4, and why the trampolines look the way they do.

## The three sites (27 Oct 2026)

- The controller transfer `0xea4c00` (a NavigationController built from the old one): its 5-byte entry
  `mov [rsp+0x10],rbx` is copied to a trampoline in the thunk page and replaced by a `jmp` to our dispatch.
- The SPACE input context callback `0xd88710` (the player's input activation, context 8): its 7-byte entry
  `sub rsp,0x38; cmp ecx,8` is copied and replaced by a `jmp` and two `nop`s.
- The movement controller setter in slot 829 of the ShipSmall vtable (`0x2b818a0`, normally `0x6cd8b0`): the slot's
  word is swapped for our wrapper (the owner publication).

Every site is written by compare-and-swap of its 8-byte word under the observer's lock, and the hooks are installed
all or nothing. Before installing, 13 functions on the observed paths are pinned whole (the transfer, the
activation callback, the setter, the creation setter, PlayerController from the Agent, Controllable take and
release, ClearOwner, the flight control's take and release, the PlayerController's load-time model queue
`0xd8dd00`, GetTrueOwner and the Lua export GetOwnerDetails) and the publication slot must hold the setter.
Configuration needs the world queue trace (all seven of its sites) and the early world trace's watches.

## The activation trampoline and stack unwinding

A RIP-indirect `jmp` at the end of a trampoline is recognised by Windows as an epilogue, and the unwinder would then
skip the trampoline's still-live stack frame. The activation trampoline therefore jumps back through `r11`
(`mov r11, imm64; jmp r11`): a register jump is not a legal epilogue, `r11` is volatile and no argument, and neither
instruction changes the flags that the copied `cmp ecx,8` set for the original `jne` after it. The trampoline's
`sub rsp,0x38` is described by its own unwind entry (UWOP_ALLOC_SMALL), registered with RtlAddFunctionTable.

## Stop and restore (27-28 Oct 2026)

The stop can mark the session inactive while it waits for the observer's lock, so configuration checks again after
taking the lock and before it publishes the hooks as enabled, and undoes its own sites if the stop came first.
Restore swaps each site back only if it still holds our value: a foreign value stays. The trampolines and their
unwind data stay allocated after restore, because an original that was admitted before may still be running.

The trampoline bytes are written into the thunk page at startup in every session, whether the observer is used or
not, so that a disabled observer adds no startup pin of its own. The world hash accepts the transfer's entry in
either form, original or our exact jump (core/gate.c `world_nav_live_prefixes`).

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
