//! Pick order: weighted picks from the libraries' selection tables walk in file order, not heap order. Four copies of
//! X4's pick jump to stubs that call po_pick: the same draws from the same generator, walked over the entries in
//! node-pool order (XML file order on every PC) in 'canonical' (the default), in X4's map order in 'observe'. A table
//! whose pool does not account for its size stops the session (stop 174). Kept C: c_kept.h + c_kept_arm.h (the entry,
//! the stubs as machine code on a near page, unwind entries, pins, swaps, arming, ownership, check, restore),
//! c_shared.h (po_page). History: docs/native/history/pick_order.md
pub mod c_api;
mod lua_export;
mod picks_apply;
mod rows_write;
mod state;
mod tables_read;
mod types;
mod walks_find;
mod window_set;

pub use state::STATE;
