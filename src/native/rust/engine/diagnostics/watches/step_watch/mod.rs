//! Step watch: says why a client stopped reporting, from a thread of its own (on in every session). When X4
//! holds the main thread past the threshold, STEP_HANG lines go into the crash note: both watched threads'
//! stacks, the process's figures, the busiest threads; from 3 s into a stretch the relay hears the client is
//! busy (NGBUSY). Turn on: native_gate_step_watch = 2000 ms (needs native_gate_crash_note); false: off. Reads
//! only; the arming, the stack walk, the module table and the system calls stay C (step_watch/c_kept.h).
//! History: docs/native/history/step_watch.md
mod c_api;
mod figures_compute;
mod hang_write;
mod lua_export;
mod marks_set;
mod state;
mod status_write;
mod stretches_compute;
mod teardown_write;
mod threads_write;
mod types;
mod watch_arm;
