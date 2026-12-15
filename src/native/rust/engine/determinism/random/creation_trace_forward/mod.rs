//! Ship generation runs inside the keyed spawn scope. Keep the original arguments, result, call site,
//! error code and unwind path intact in both builds.
pub mod c_api;
mod forward_run;
mod scoped_run;
mod types;
