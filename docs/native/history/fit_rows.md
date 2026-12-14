# Fit rows: history

The investigation the flight-integration trace served, and what it found. The module: `diagnostics/traces/fit_rows.h`
(old `lockstep_fit_rows.h`); the Windows hooks: `diagnostics/traces/fit_trace_win.h`; the Linux hooks:
`linux/gate_fit_trace.h`. Oldest first.

## Why: a split between Windows and Linux at tick 1203 (22 Nov 2026)

A world census of a paired Windows and Linux run parted at tick 1203: two ships flown by X4's Steering model had
velocities 1 to 3 ulps apart while their model state was equal. The trace was built to find where.

The Steering step (Windows `0xec7200`) calls the flight integration wrapper `0x1197fe0` at `0xec92c0`. The wrapper
widens the velocities at `[rdx]` to doubles, calls `0x1197970 -> 0x1195570`, and narrows the result back into `[rdx]`.
On Linux the step `0x13e9d50` calls `0x19fc190` at `0x13eacf8`, with the velocities in at `[rdx]` and the result out as
doubles at `[rsi]`. The two executables pass the same data in another shape, so rows are paired offline by equal
inputs. A pair with equal inputs and different results would put the difference inside the integration.

Result: all 16 integration calls at ticks 1202 and 1203 were bit-identical on both builds, and the outputs are stored
straight into the bank. Something after the Steering step rewrote the velocities.

## Step rows (22 Nov 2026)

The flight module's Steering wrappers (Windows `flight_update`, Linux `lxf_update`) call an optional observer before
and after each update. The trace sets it and writes a step row: the bank's first 0xc0 bytes and the model's steering
output (`+0x1d0`), with the update's cheap flag in the thread word. Open rows are kept in a 64-slot table by thread ID,
not in thread-local storage, because the Linux gate links nothing but libc. Every update at 1202 and 1203 left
bit-identical banks on both builds; the census's bank at 1203 is a later state made from the step's result, and only
that differed. A row left open by an update that raised is dropped at that thread's next update.

## Frame and SetVelocity rows (23 Nov 2026)

The trace also took entry detours, for its window, on the frame function (Windows `0x3df3f0`, Linux `0x18a3980`: a
component's transform and velocity into a frame, from the published view cache) and on
`NavigationController::SetVelocity` (Windows `0xea5790`, Linux `0x141fe50`), with the caller's RVA in the row. They
traced the split from the committed bank through SetVelocity to the physics body's velocity. The body's velocity
came straight from the physics engine's step, and the difference sat in one word: the first non-penetration
effective mass of one contact constraint. Windows builds that constraint from the body pair cache in a copy of the
function whose compiler associated the sum of eight terms its own way. The fix went into the Linux gate's island
order (under `native_gate_contact_mass`): a pair whose constraint came from the cache takes that copy's formulas.
With it, the long census stayed equal to tick 1500 where it had parted at 1203.

## Region object search rows on Linux (23 Nov 2026)

For the next split near tick 1546, the Linux gate also traced the two calls of the region object search (Linux
`0x1f47b20`, Windows `0x7884a0`) in the find-recyclable-with-yield-in-sector action (Linux call sites `0xe120b2`,
`0xe12128`): the sector, the position, the frame, the player object and the object found. Windows has no such rows.

## Where it stands

The split it was built for is found and fixed. No tool reads FIT_ROW lines; the probe only writes them to the log.
Native Linux work stopped on 4 Dec 2026, so no paired run uses the trace any more.
