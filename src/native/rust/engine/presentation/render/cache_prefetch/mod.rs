//! Cache prefetch (performance, identical results; idea B01): X4's view cache build (U::Component::BuildCache
//! 0x3d4a80, every step, recursive over the whole component tree) walks each component's children vector and reads
//! every child's cache flags (+0x1e0) first: in the sampled runs that load is the build's hottest instruction (a
//! cache miss per child, ~45 % of the build). With this module the loop head also issues a prefetch of the flags of
//! the child K places ahead in the same vector (only while that slot lies inside the vector X4 iterates), so the
//! line is on its way while the current child's subtree is built. The hint changes no value X4 reads.
//! CACHE_PREFETCH reports hook hits and hints issued per step. One gate-owned counter is incremented per
//! child, including those too close to the end for a hint. CPU cache residency is unknown.
//! Turn on: native_gate_cache_prefetch (K, 1..15; 0 off). C: presentation/render/cache_prefetch.h (empty entries).
//! The independent native_gate_cache_clean=count diagnostic measures the upper bound on skippable visits.
//! It takes the same site instead of prefetching. Both switches default to off.
mod c_api;
mod cache_clean;
pub(crate) mod cache_verify;
mod lua_export;
mod site_switch;
mod state;
mod status_write;
mod x4_needs;
