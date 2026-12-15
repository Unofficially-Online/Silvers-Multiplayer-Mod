//! The navigation index: the table rows with navigation bytes, built as a capture reads them or rebuilt at its
//! close (C: world_nav_build_open, world_nav_build_publish, world_nav_index_rebuild).
use x4::RunTable;

use super::super::world_nav::RAW_BYTES;
use super::items_read::item_at;
use super::state::{STATE, stage};
use super::types::CREATED_MAX;

/// Start the index a schema-2 capture builds as it reads: its buffer ready for `total` rows, or not usable.
pub fn build_open(total: u32) {
    let nav = &STATE.nav;
    nav.build_ok.set(0);
    nav.build_count.set(0);
    if total > nav.build_capacity.get() {
        if let Some(old) = nav.build.get() {
            old.release();
        }
        nav.build_capacity.set(total + CREATED_MAX);
        let table = RunTable::<u32>::allocate(nav.build_capacity.get() as usize);
        nav.build.set(table);
        if table.is_none() {
            nav.build_capacity.set(0);
            return;
        }
        crate::diagnostics::mem_count::buffer(&nav.build);
        crate::diagnostics::mem_count::buffer(&nav.index);
    }
    nav.build_ok.set(i32::from(nav.build.get().is_some()));
}

/// Make the index a capture built the current one; the old buffer becomes the next build buffer.
pub fn build_publish() {
    let nav = &STATE.nav;
    let index = nav.index.get();
    let capacity = nav.index_capacity.get();
    nav.index.set(nav.build.get());
    nav.index_capacity.set(nav.build_capacity.get());
    nav.index_count.set(nav.build_count.get());
    nav.build.set(index);
    nav.build_capacity.set(if index.is_some() { capacity } else { 0 });
    nav.build_count.set(0);
    nav.build_ok.set(0);
}

/// Build the index again from the table's first `total` rows (a capture without a build buffer).
pub fn rebuild(total: u32) -> bool {
    stage(c"nav_index");
    let nav = &STATE.nav;
    if total > nav.index_capacity.get() {
        if let Some(old) = nav.index.get() {
            old.release();
        }
        nav.index_capacity.set(total + CREATED_MAX);
        let table = RunTable::<u32>::allocate(nav.index_capacity.get() as usize);
        nav.index.set(table);
        if table.is_none() {
            nav.index_capacity.set(0);
            return false;
        }
    }
    nav.index_count.set(0);
    let index = nav.index.get().expect("world_nav_index");
    for i in 0..total {
        if item_at(i).nav_raw_length as usize == RAW_BYTES {
            index.set_at(nav.index_count.get() as usize, i);
            nav.index_count.set(nav.index_count.get() + 1);
        }
    }
    stage(c"complete");
    true
}
