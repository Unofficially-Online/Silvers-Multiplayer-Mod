# Code protect: history

What was found, and why the code is the way it is. The module: `src/native/engine/x4/code_protect.h` (was
`lockstep_code_protect.h`). Newest last.

## 2026-12-04: pages that run code keep the right to run
The gate's installers make pages writable while other threads may run code there: X4's code pages (sites written by
compare-and-swap) and the gate's own stub pages, where a new stub is written next to stubs that threads already run
(26 writers in 12 files wrote stub pages). A thread that enters a page while it cannot run code takes an execute
fault. Two ways led there:
- a writer asked for PAGE_READWRITE on a page that runs code: the page could not run until the writer put the old
  protection back, and any thread that entered it meanwhile faulted;
- two writers on one page, each "make it writable, write, put back what was there": the first to finish put back the
  protection it saw while the other still wrote (a write fault), and the second put back the first one's temporary
  protection, which could leave the page writable and not runnable for good.

Now nothing takes the right to run away (PAGE_READWRITE becomes PAGE_EXECUTE_READWRITE, PAGE_WRITECOPY
PAGE_EXECUTE_WRITECOPY, PAGE_READONLY PAGE_EXECUTE_READ; such requests are counted as raised, with the first pages
and callers kept). Writers are counted per page: the first records the protection and makes the page writable, a
later one is told the recorded protection as its old one, and only the last one to leave puts a protection back. A
request without a write right is a writer leaving. If the system refuses the last one's request the page is dropped
from the count (still writable and runnable), so a writer's retry (world values, rotation: open again, then put
back) finds it as it is and is not counted twice.

A page that cannot run code (a vtable in .rdata, a stub page still being filled, a data page) and the deliberate
traps (PAGE_NOACCESS, PAGE_GUARD) get the call as written.

A teardown crash investigated that day was not one of these: its call target lay outside the image, a torn split
call that determinism/navigation/nav_mesh.h's nmesh_split_cas now rewrites behind a jump to itself.

## The macro
Every VirtualProtect written in the gate's sources goes through code_protect(): the object-like macro at the end of
the file, defined after the system headers and the counting wrappers (diagnostics/mem_count.h), so calls and the
function's value (make_thunk_using, the rotation and world-value helpers take VirtualProtect as a value) both reach
it. A test's own VirtualProtect hook, a macro defined before the gate's source, stays under the wrapper.

## Freezes
The portable math freezer takes the lock before it suspends the other threads and leaves it after the thaw, so no
suspended thread holds the lock while the freezer writes. The lock is re-entrant for its owner (counted).
