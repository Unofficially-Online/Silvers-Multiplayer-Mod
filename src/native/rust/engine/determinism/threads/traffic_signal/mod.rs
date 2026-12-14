//! Traffic signal: X4's reader locks signal their writer only while one waits; the simulation is unchanged. The
//! last reader to leave a mass-traffic or view-cache lock signalled its event, a system call, even with no writer
//! waiting; thirteen such calls go through stubs on our page that skip a free lock. A site someone else changes is
//! left alone and counted; nothing stops. On in every session (native_gate_traffic_signal). C twin:
//! determinism/threads/traffic_signal.h.

pub mod c_api;

mod copy_restore;
mod lua_export;
mod signal_arm;
mod site_install;
mod sites_restore;
mod sites_verify;
mod state;
mod status_write;
mod stubs_write;
mod types;
