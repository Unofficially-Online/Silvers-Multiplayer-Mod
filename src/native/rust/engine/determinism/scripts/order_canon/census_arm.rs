//! The census armed (native_gate_address_order): the first sample at arming, the second at the named tick from the
//! row drain on the UI thread (C's ao_arm, ao_on_tick, ao_sample, ao_sample_map).
use core::sync::atomic::Ordering;

use x4::data::{macro_db, ware_db};
use x4::{Address, CText, OwnCells, OwnTable, crt, gate, image};

use super::census_write::write_rows;
use super::maps_read::read_map;
use super::state::STATE;
use super::types::{CENSUS_ENTRIES, CENSUS_TICK_LIMIT, Entry, PHASE_ADMITTED};

/// C's ao_by_address: by address, ascending.
fn compare_by_address(a: &Entry, b: &Entry) -> i32 {
    if a.address < b.address { -1 } else { i32::from(a.address > b.address) }
}

/// One database map sampled: walked into a scratch table (allocated and freed around it), sorted by address, its
/// total noted for sample `when` and kind `kind`, its rows written.
pub fn arm_map_sample(when: u32, kind: u32, map: Address) {
    let Some(table) = OwnTable::<Entry, CENSUS_ENTRIES>::allocate() else {
        STATE.census_stage.set(CText::of(c"page"));
        return;
    };
    table.with_mut(|entries| {
        let (total, partial) = read_map(map, entries);
        crt::sort(&mut entries[..total], compare_by_address);
        STATE.census_totals.with_mut(|totals| totals[when as usize][kind as usize] = total as u64);
        write_rows(when, kind, &entries[..total], i32::from(partial));
    });
    let _ = table.release();
}

/// Both databases sampled (macros, then wares), each when its global holds one.
fn arm_samples(when: u32) {
    if let Some(database) = image::read_global::<u64>(&macro_db::global::INSTANCE)
        && database != 0
    {
        arm_map_sample(when, 0, Address::new(database as usize).offset(macro_db::DATABASE_MAP));
    }
    if let Some(database) = image::read_global::<u64>(&ware_db::global::DATABASE)
        && database != 0
    {
        arm_map_sample(when, 1, Address::new(database as usize).offset(ware_db::DATABASE_MAP));
    }
}

/// Before the snapshot load, on the MoveWorker: the census armed for its second sample at `tick` and the first
/// sample taken; a rerun with the same tick is accepted.
pub fn arm(tick: u64) -> bool {
    if STATE.census_armed.is_set() {
        return STATE.census_tick.get() == tick;
    }
    if !(1..=CENSUS_TICK_LIMIT).contains(&tick) {
        STATE.census_stage.set(CText::of(c"tick"));
        return false;
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return false;
    }
    if STATE.census_ring.get().is_none() {
        STATE.census_ring.set(OwnCells::allocate());
        crate::diagnostics::mem_count::buffer(&STATE.census_ring);
    }
    if STATE.census_ring.get().is_none() {
        STATE.census_stage.set(CText::of(c"page"));
        return false;
    }
    STATE.census_tick.set(tick);
    STATE.census_rows.store(0, Ordering::SeqCst);
    STATE.census_sampled.store(0, Ordering::SeqCst);
    STATE.census_armed.set(true);
    STATE.census_stage.set(CText::of(c"armed"));
    arm_samples(0);
    true
}

/// From the row drain on the UI thread (gate_tick does not run there): the second sample, once, at or after its
/// tick.
pub fn arm_tick_sample() {
    if STATE.census_armed.is_set()
        && gate::active()
        && gate::boot_phase() == PHASE_ADMITTED
        && gate::tick() >= STATE.census_tick.get()
        && gate::on_frame_thread()
        && STATE.census_sampled.compare_exchange(0, 1, Ordering::SeqCst, Ordering::SeqCst).is_ok()
    {
        arm_samples(1);
        STATE.census_stage.set(CText::of(c"sampled"));
    }
}
