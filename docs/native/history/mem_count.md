# Memory count: history

Why the gate counts its own allocations, and what the row's figures mean. The module: `diagnostics/mem_count.h`
(old `lockstep_mem_count.h`); its test: `diagnostics/tests/test_mem_count.h`.

## A long session grows (2 Dec 2026)

In a four-client session X4's private memory grew from 10.5 to 14.3 GB over 51,000 ticks. The question was how much
of that was the mod's own. The MEMORY row names the process's figures and the gate's own part:
- `private=`, `ws=`, `peak_ws=`: the process (K32GetProcessMemoryInfo: PrivateUsage, WorkingSetSize,
  PeakWorkingSetSize). `process=unread` is appended when that call is missing or fails.
- `heap=`, `heap_n=`: the gate's live CRT heap bytes (`_msize` of every block it holds) and the block count.
- `heap_in=`, `heap_out=`: bytes the gate has asked for and given back since the DLL loaded.
- `virtual=`, `virtual_n=`: bytes the gate's VirtualAlloc calls committed less those it released, and its live
  regions.

The probe adds the UI Lua state's memory (`lua_kb=`, collectgarbage('count'): X4's own UI Lua together with ours).
`tools/dev/memgrow.py` reads the MEMORY rows of client logs beside its outside samples of every X4 of a run.

## How the counting works

Every malloc, calloc, realloc, free, VirtualAlloc and VirtualFree written in the gate's sources goes through a
counting wrapper: macros defined after the system headers, so the gate's translation unit calls the wrappers and the
wrappers call the same functions with the same arguments. The header is therefore the first one the gate includes.
A commit of pages already committed counts each call (the macro arena's 0x200-byte slots, several on one page), so
`virtual=` is what the gate asked for, an upper bound of what it holds. A release counts the pages actually committed
in the allocation, found by walking it with VirtualQuery. Nothing reads these counters but the status: no simulation
state, no digest and no order changes.
