//! Physics calls: X4's physics step without two needless system calls; the simulation is unchanged.
//! X4 calls Sleep(0) after every Jolt job, though all jobs run on the simulation thread. It also signals an event at
//! the end of every read of its collision-ignore map, though no writer waits. Both calls go to small stubs instead:
//! a spin, and a signal only while a writer holds the lock. Turn on: native_gate_physics_calls (on in every session,
//! Windows gate; a client's own choice). Limits: a site someone else changes is left alone and counted; nothing
//! stops. The stubs, their pages, the site check and the frozen switch of a site are a kept C part (c_kept.h,
//! c_kept_site.h). History: docs/native/history/physics_calls.md
mod c_api;
mod lua_export;
mod pin_view;
mod session_arm;
mod sites_check;
mod state;
mod status_write;
mod types;
