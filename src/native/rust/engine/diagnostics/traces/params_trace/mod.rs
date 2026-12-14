//! The fixture ships' flight parameter updates, reported by gate.params.
//! History in docs/native/history/params_trace.md.
mod c_api;
mod calls_record;
mod entry_install;
mod lua_export;
mod state;
mod x4_needs;

use super::velocity::trace;
