# Unwind: history

What was found, and why the code is the way it is. The module: `src/native/engine/x4/unwind.h` (was
`lockstep_unwind.h`), with its Lua functions in `x4/lua/unwind_lua.h`. Newest last.

## 2026-11-27: stack walks stopped at the first stub
Found with the battle split's animation clock stub, then checked on Windows 11 (build 26200, x4/tests/test_unwind.h):
- RtlCaptureStackBackTrace walks only code that lies in a loaded image. It stops at the first frame whose return
  address is on a page the gate allocated, whether or not that page has an RtlAddFunctionTable entry, and applies no
  leaf rule there either: a stub that is called and calls on without touching rsp ends the walk just the same. Every
  stack the gate searched (view_ui_scope's UI and camera frames, the animation listeners' cache build, the runtime
  IDs' site table, the UI lazy calls' Lua frame) ended at the first stub frame under the test.
- RtlLookupFunctionEntry and RtlVirtualUnwind read the RtlAddFunctionTable entries. A version 1 entry is unwound as an
  epilogue (a leaf: rip from [rsp]) where the instruction at the return address is ret, a jmp rel out of the entry or
  jmp [rip] (the unwinder reads the code there): a stub that returns from its call into its jmp [rip] back unwinds
  wrong with any version 1 entry. A version 2 entry without epilogue codes is never read as an epilogue.

So the gate's stack tests walk with unwind_capture (RtlCaptureStackBackTrace's contract on RtlVirtualUnwind, through
the registered stubs), and every stub that calls out from its page has a version 2 entry (unwind_stub_add): the
stub's own pushes and allocations (unwind_op_t, in the stub's order) and, when the stub runs in X4's frame (jumped to
from inside a function), the unwind codes X4's unwinder applies at the jump's site, read from the image's .pdata
(chains flattened, the prologue up to the site). X4's saves are moved by the stub's own stack, since the unwinder
reads them from the rsp it starts at. From the stub's call the walk goes on to the function's caller as it would from
the site, its registers restored alike. A stub entered by a call (site 0) unwinds its own frame and returns to the
call's return address.

Not described: X4's exception handlers in a jumped-from frame (a C++ exception through a stub's call skips that
frame's cleanups; before, it could not be unwound at all) and the few bytes of a stub's own epilogue (an asynchronous
sample there reads the frame one push off). The unwind information lives on arenas near the image (an entry's RVAs
reach 4 GB); the RUNTIME_FUNCTIONs sit in unwind_entries, so a walk knows a stub frame by its entry's address. The
status row counts the stubs walks crossed (crossed=) and the crossings where the frame above was no call's return
address (odd=).

## 2026-12-03: X4's frames without ntdll's module lookup
Most frames of a walk are X4's. Its function table is now searched in the module (the same rule as
RtlLookupFunctionEntry: the entry whose [BeginAddress, EndAddress) holds the RVA), without ntdll first finding the
module and taking its lock: about 18% of a 30-frame walk measured offline, when the walks were 1.6 ms of the
MoveWorker's 33 ms step in a two-client battle. Only the image whose headers name the running build's table is
searched so; a pc of the image that no entry holds, and every pc elsewhere (the gate's stub pages, other modules),
still goes to RtlLookupFunctionEntry.

## 2026-12-04: kept recipes
The walks took 3.7 ms of a 57 ms step in a two-client battle (1.8 ms view_ui_scope's, 1.4 ms the animation clock's).
A walk's frames are return addresses, so each stands after its function's prologue, and what RtlVirtualUnwind does
there is the same every time: rsp grows by the frame's size, rip is the word below the new rsp, and each restored
nonvolatile register comes from a fixed place of the frame (the unwind codes, or the epilogue at the address, which
the unwinder runs instead and which undoes the same frame). The first full unwind of an address is kept as that
recipe: the size, and where each restored register was read, as RtlVirtualUnwind's context pointers report it. The
next walks apply it without the function lookup and the unwinder. Kept only where the recipe is certain:
- code that stays: X4's image (its function table), the gate's own module, and the gate's registered stubs (an entry
  added or dropped starts a new generation: every recipe is learned again);
- a function with a frame register (its unwind information, chained parents included, names one) holds only while
  that register is as far from rsp as when it was learned (a frame with a dynamic allocation takes the full unwind);
- the 32 bytes at the address are the ones learned (the unwinder reads them for its epilogue test: a patch written or
  taken back there later means the full unwind and a new recipe);
- the recipe, applied to the registers before the unwind, gives exactly what RtlVirtualUnwind gave (checked when it
  is learned), the return address was read below the new rsp, and no other register changed.
Everything else takes the full unwind as before (the thread's first frames in kernel32 and ntdll, other modules, an
address seen for the first time). Every 256th walk is also done in full and compared ('verify': every one). A
difference counts (fast_failures, an ERROR row through the degraded watch), gives the full walk's frames and turns the
recipes off for the session. Status: fast=mode hits= (frames by recipe) misses= (frames by the full unwind) learned=
verified= (walks compared) fast_failures=.

## Diagnostics
native_gate_unwind_compare decides every stack test on RtlCaptureStackBackTrace's walk too and counts differences
(UNWIND compare=). native_gate_unwind_audit lists every committed private executable region (the stub pages, the
thunk page) with its bytes and the entries that cover it, in UNWIND_AUDIT rows of 256 bytes; regions above 1 MB are
left out (a JIT's, a test's image copy). tools/dev/check_stub_unwind.py disassembles the rows and lists every call
whose return address has no entry.

## Builds
The .pdata location is the running build's (the hotfix has five more functions); tests may give a synthetic image's.
