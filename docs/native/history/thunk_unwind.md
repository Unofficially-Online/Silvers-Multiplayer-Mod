# Thunk unwind: history

What was found, and why the code is the way it is. The module: `src/native/engine/x4/thunk_unwind.h` (was
`lockstep_thunk_unwind.h`). Newest last.

## Why only relocated stack-changing prefixes
A trampoline runs the first bytes of an X4 function, then jumps back into it. When those bytes push registers or
lower the stack, the Windows unwinder must be told, or a C++ exception or a profiler's stack walk that passes through
the stub stops there. Only such prefixes get entries. The records describe the copied instructions, never the rest
of X4's prologue. They have no exception handlers and do not promise our observer's cleanup when an X4 C++ exception
crosses a C wrapper.

## Registration is permanent
The table is static storage pinned with the DLL. A registered table and the sealed page stay resident even when the
later X4 compare-and-swap fails or a stop restores the entry: removing a function table while another thread may be
unwinding through it is not safe.

## The jump back uses r11
The jump from the copied prefix back into X4 is `mov r11, target; jmp r11` (13 bytes), not `jmp [rip]` (see
thunk_emit). The unwinder takes an `ff 25` jump for a tail epilogue while the copied stack adjustments are still in
effect. An entry therefore ends 13 bytes after the copied prefix.
