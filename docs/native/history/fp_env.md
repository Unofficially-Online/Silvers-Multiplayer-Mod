# FP env: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/fp_env.h`
(before the move `lockstep_fp_env.h`). Newest last.

## 2026-10-29: X4 sets flush to zero on one thread only

X4::GameClient::Init (0x1223ce0) calls 0x14dd0e0 (at 0x1225ee7), which sets MXCSR flush-to-zero on the main thread
(MainMessageLoop) only. Threads started later begin with the default MXCSR and run X4::ThreadStartHook (0x96350)
through g_ThreadStartHook (0x38f9d58), which the thread procedure (0x14b7740) calls. The Linux build never writes
MXCSR. Main-thread arithmetic that underflows therefore flushes on Windows and not on Linux, and any driver or
overlay that changes a thread's MXCSR changes its results (class E of the cross-platform float inventory). Seen at
arm: values 1f80:42 and 9f80:1 with the UI thread on 1f80, so the one 9f80 is, by inference, the main thread.

'default': every X4 thread computes under MXCSR control 0x1f80 (round to nearest, flush-to-zero and
denormals-are-zero off, exceptions masked), the value Linux uses:
- at arm (UI thread, before the first admitted frame): the UI thread directly, and every other thread whose start
  address lies in X4.exe through SetThreadContext while all other threads are suspended (the sticky flags kept);
- threads started later: g_ThreadStartHook points to a wrapper that runs X4::ThreadStartHook and then sets the
  value;
- every gate frame, on the thread that runs the gate hook, before the frame: set again if anything changed it
  (repairs_ui);
- the first admitted frame and every 600 ticks after: all other X4 threads, the UI thread among them, read under
  suspension and set again where they deviate (repairs_worker).
'observe': nothing is written; the values of the X4 threads at arm, at the first admitted frame and every 600 ticks
are counted.

Pins: X4::ThreadStartHook, the thread procedure and the flush-to-zero setter. Stop reason 158 if g_ThreadStartHook
changes. Restored at the stop: the hook pointer, the UI thread's MXCSR and the recorded values of the threads that
still run (only those the arm changed); the calling thread, the main thread when the gate stops in its hook, is
restored directly.

## 2026-10-30: the per-frame check on the gate hook's thread

The per-frame check runs on the thread that runs the gate hook (the main thread; the MoveWorker has joined by
then), not on the UI thread. No thread is suspended during the load: the first sample waits for the first admitted
frame, because the asset loader's race is timing sensitive (see the shape order module).

## 2026-11-01: on by default

The session defaults turned every lockstep fix on: native_gate_fp_env = 'default' in every session. The old top
comment's "default off" dates from before this.

## 2026-12-02: one gate for both X4 builds

The pins are mapped to the hotfix build through the build table like every other pin.
