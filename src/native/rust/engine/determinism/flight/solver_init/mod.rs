//! Solver init: the simulation objects X4 builds start from zero bytes, not from what the heap held before. X4's
//! allocator does not clear and its constructors leave fields unset, so a new motion solver read heap residue
//! that differed per PC. Each of the 2,299 pinned allocations (solver_init_sites) goes through a thunk
//! of its own to an allocation stub on our page near the image, which fills the block at the allocation before
//! X4 writes in it; the player controller's three in-place solvers are filled at their constructor call. Other
//! modules' pins see X4's original call bytes. On in every session: native_gate_solver_init (diagnostic modes
//! 'measure', 'cross', 'verify'). Stop 254: a site, the page or a site's window changed. Status SOLVER_INIT;
//! rows SOLVER_INIT_SITE and SOLVER_INIT_ROW. History: docs/native/history/solver_init.md
mod block_fill;
mod bytes_unpatch;
mod c_api;
mod call_check;
mod lua_export;
mod measure_read;
mod page_write;
mod sites_install;
mod state;
mod status_write;
mod types;
