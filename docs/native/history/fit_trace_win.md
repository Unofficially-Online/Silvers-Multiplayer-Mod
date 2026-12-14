# Fit trace, Windows: history

How the Windows hooks of the flight-integration trace work, and why each is built so. What the trace was for and
what it found: `docs/native/history/fit_rows.md`. The module: `diagnostics/traces/fit_trace_win.h` (old
`lockstep_fit_trace_win.h`). Oldest first.

## The integration call (22 Nov 2026)

The Steering step's call of the flight integration wrapper `0x1197fe0` at `0xec92c0` is retargeted: its rel32, by
compare-and-swap, points at a stub on a page within 2 GB that jumps to `fitw_hook`. The hook notes the five
arguments' leading bytes, calls the wrapper with them (rcx, rdx, r8, r9 and the stack argument, since the wrapper
reads `[rsp+0x28]` at its entry) and notes them again. Arming checks the wrapper's first ten bytes (push rbx;
sub rsp,0x60; movups xmm2,[rdx]) and refuses a call site whose rel32 would straddle a 16-byte line, so one
compare-and-swap swaps it at once. Armed on the UI thread before the first tick, restored at the stop.

## Step rows (22 Nov 2026)

The Steering step `0xec7200` is reached through the flight module's wrapper `flight_update`, which owns the vtable
slot. The trace sets that wrapper's optional observer: a row with the bank's first 0xc0 bytes and the model's
steering output (`+0x1d0`) before and after, the update's cheap flag in bits 56..62 of the row's thread word. A row
left open by an update that raised is dropped at the same thread's next update.

## Frame function and SetVelocity (23 Nov 2026)

The frame function `0x3df3f0` (a component's transform and velocity into a frame, from the published view cache;
rcx the component, rdx the matrix out, r8 the velocity out, r9 the frame, two stack bytes) gets an entry detour.
Its first instructions, `cmp r9,rcx` (3 bytes) and `je rel32` (6 bytes) to `0x3e021f`, become a `jmp rel32` to a
stub that jumps to the hook. The trampoline replays the compare, takes the jump absolutely, and jumps back to
`0x3df3f9`.

`NavigationController::SetVelocity` `0xea5790` (rcx the controller, rdx two vec4 velocities) gets an entry detour
too. Its first seven bytes (`mov rax,rsp; mov [rax+0x18],rbx`) are replayed in a trampoline that jumps back to
`0xea5797`. Each row carries the caller's RVA, the controlled object (controller `+0x28`) and the controller's stored
velocity (`+0xa0`).

## One gate for both X4 builds (2 Dec 2026)

The addresses go through the build table. The frame detour checks nine exact bytes, including the jump's
displacement, so it arms only where those bytes match.
