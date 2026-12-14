//! Match MXCSR control bits across X4 threads while retaining each thread's sticky flags.
//! Observe mode only counts the values found. Default mode also repairs the frame thread on each tick.
//! See docs/native/history/fp_env.md.
mod c_api;
mod control_set;
mod environment_arm;
mod environment_restore;
mod hook_install;
mod lua_export;
mod status_write;
mod x4_needs;
