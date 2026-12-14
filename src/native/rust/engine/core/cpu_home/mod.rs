//! CPU home: runs this X4 on the cores with the largest L3 cache (AMD X3D), where its step is faster.
//! Optionally it also gives the simulation thread a core of its own. Where the largest L3 is at least half as
//! large again as the next, the process gets its processors as its default CPU sets (this process only, gone
//! with it). Several X4 of ours on one PC share a list (Local\x4mp-cpu-home-2): one owns the large cache, and
//! an X4 whose step has been longer than the owner's for a while takes it over. Turn on: native_gate_cpu_home
//! = true (session default) or 'any'; native_gate_cpu_core (excluded, off). Limits: wall-clock only; it
//! leaves one L3, equal L3s, under 6 cores and a hand-set affinity alone.
//! History: docs/native/history/cpu_home.md
mod arm_tick;
mod c_api;
mod list_look;
mod lua_export;
mod policy;
mod processor_read;
mod sets_apply;
mod state;
mod status_write;
mod types;
