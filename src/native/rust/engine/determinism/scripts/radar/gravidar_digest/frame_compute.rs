//! The digest of one admitted tick (the Gravidar pass of that frame is joined).
use x4::data::gravidar;
use x4::sync::X4Lock;
use x4::{Address, CText, gate, image};

use super::sectors_read::sectors_read;
use super::sources_read::sources_read;
use super::state::STATE;
use super::units_read::{tree_walk, unit_digest};

/// Clears this tick's sums.
fn sums_clear() {
    for counter in [
        &STATE.units,
        &STATE.unmapped,
        &STATE.factors,
        &STATE.times,
        &STATE.classes,
        &STATE.passive,
        &STATE.sectors,
        &STATE.sector_unmapped,
        &STATE.deadlines,
        &STATE.attention,
    ] {
        counter.set(0);
    }
    STATE.active.set([0; 2]);
    STATE.active_digest.set([0; 2]);
    STATE.active_unmapped.set([0; 2]);
}

/// Every bucket's unit tree under X4's own bucket lock; false when a tree cannot be read.
fn buckets_read(worker: Address) -> bool {
    for b in 0..gravidar::UNIT_BUCKETS as usize {
        let lock = X4Lock::at(
            worker.offset(gravidar::BUCKET_LOCKS + b * gravidar::proposed::BUCKET_LOCK_STRIDE as usize),
        );
        let trees = worker.offset(gravidar::BUCKET_TREES + b * gravidar::BUCKET_TREE_STRIDE as usize);
        let ok = lock.plain(|| tree_walk(trees, &mut unit_digest));
        if !ok {
            return false;
        }
    }
    true
}

/// Slot 6 of an admitted frame: takes the digest of every radar input. false: the stage tells how far it got.
pub fn frame_compute() -> bool {
    sums_clear();
    STATE.tick.set(gate::tick());
    let worker = image::load_global(&gravidar::global::INSTANCE);
    let vtable_ok =
        !worker.is_null() && worker.read::<usize>() == Some(image::p(gravidar::global::VTABLE.rva) as usize);
    if !vtable_ok {
        STATE.stage.set(CText::of(c"worker"));
        return false;
    }
    if !buckets_read(worker) {
        STATE.stage.set(CText::of(c"tree"));
        return false;
    }
    if !sources_read(worker.offset(gravidar::PENDING_ACTIVE_SOURCES), 0)
        || !sources_read(worker.offset(gravidar::PENDING_REMOVED_SOURCES), 1)
    {
        STATE.stage.set(CText::of(c"active"));
        return false;
    }
    if !sectors_read(worker) {
        STATE.stage.set(CText::of(c"sectors"));
        return false;
    }
    STATE.stage.set(CText::of(c"ok"));
    true
}
