//! Quiet cells: the region pass asks X4 only for the cell entries it would act on. X4 walks every region of the
//! cluster for every cell entry on every pass, mostly to find nothing to do; this answers that first with X4's
//! own arithmetic, operation for operation, and skips the quiet ones (or, in check mode, compares them).
//! Turn on: native_gate_quiet_cells = true or 'check' (session default on; needs the region reader).
//! A part of the region camera by include: it reads that module's store readers and facts through imports.
//! History: docs/native/history/quiet_cells.md
mod c_api;
mod entries_verify;
mod generate_filter;
mod levels_find;
mod lua_export;
mod module_arm;
mod quiet_resolve;
mod regions_read;
mod state;
mod status_write;
mod types;
