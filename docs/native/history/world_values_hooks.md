# World values hooks: history

How the world values trace hooks X4 and why its patching keeps every obligation.

## Two entries (28 Oct 2026)

Both hooked entries start with the same five bytes, a home-slot store `mov [rsp+0x10],rbx`: the script variable
assignment `0xcc6710` and the find's result store `0xd2ab50`. The trampolines (thunk 3584 and 3648) are emitted at
startup with every other trampoline, before the shared page is made executable once. Configuring replaces each
entry's first five bytes with a `jmp` by compare-and-swap of its 8-byte word.

Pinned whole before patching, besides the world action pins: the registry Find, the AI script context's
constructor and import, both hooked functions, FindComponentAction::Execute (and its vtable's slot 3 must still be
it), Value_Release and a function it calls, Random::U64, the candidate search `0xc5f680` that the find actions
share, and three more functions on those paths (`0xcd3d60`, `0xd34980`, `0x79f020`).

## Patch failures are kept (28 Oct 2026)

Opening the page for writing, the swap, restoring the protection and flushing the instruction cache can each fail.
A failure is counted and its bit kept in `patch_errors`. The page's original protection is remembered once: a
failed earlier restore must not turn the temporary read-write-execute into the new target. A pending protection or
flush is retried at the stop. A site whose swap succeeded but whose protection or flush failed still counts as ours,
so a rollback undoes it too.

## One binding

The first configure binds the trace to this run: image, thunk, boot options and start time, slot, port, the run's
secret and the initial state digest. A loading-UI reload repeats the configure; the repeat only checks that binding,
the trace's health, both patched words and the trampolines, and never clears captures, counters, the stop, failures
or pending clean-up. It also installs the capture of unresolved action owners (world_unknown) as the action trace's
callback.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
