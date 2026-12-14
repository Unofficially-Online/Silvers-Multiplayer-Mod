//! Order the undelivered suffix of each due-event batch by runs of consecutive sources. The native
//! delivery loop still releases the slot, so always deliver its contents after reordering.
//! History in docs/native/history/event_order.md.
mod batch_read;
mod c_api;
mod deliveries_apply;
mod entry_install;
mod lua_export;
mod passes_sort;
mod rows_record;
mod runs_identify;
mod runs_order;
mod status_write;
mod types;
mod x4_needs;
