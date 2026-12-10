//! The construction ID counter put back at the edges of this client's UI work: what the station editor draws
//! locally between two of the simulation's own moments goes back, so the counter stays the same on every client.
use x4::sync::X4Lock;

use super::c_api;
use super::state::STATE;

/// The counter is kept: armed, not stopped, on the UI thread (C's uicons_cid_live).
fn live() -> bool {
    c_api::ids_on() != 0
        && c_api::build_armed() != 0
        && c_api::replay_stopped() == 0
        && x4::os::thread_id() == c_api::ui_thread()
}

/// X4's lock around the counter.
fn lock() -> X4Lock {
    X4Lock::at(c_api::id_lock_at())
}

/// Its value now is the canonical one; the window opens (C's uicons_cid_snapshot).
fn snapshot() {
    lock().plain(|| STATE.ids_canonical.set(c_api::id_counter_at().load_plain::<u64>()));
    STATE.ids_window.set(1);
}

/// The draws since the snapshot go back, counted (C's uicons_cid_rewind).
fn rewind() {
    if STATE.ids_window.get() == 0 {
        return;
    }
    lock().plain(|| {
        let counter = c_api::id_counter_at();
        let now = counter.load_plain::<u64>();
        let canonical = STATE.ids_canonical.get();
        if now > canonical {
            c_api::add_ids_rewound(now - canonical);
            c_api::count_ids_rewind();
            counter.store_plain(canonical);
        }
    });
}

/// uirep_ui_move: this client's UI move starts (the simulation ran before: the counter is canonical) or ends and
/// its draws go back (C's uicons_cid_ui).
pub fn ui_move(enter: bool) {
    if !live() {
        STATE.ids_window.set(0);
        return;
    }
    if enter {
        snapshot();
    } else {
        rewind();
        STATE.ids_window.set(0);
    }
}

/// gate.runtime_ids_probe: the probe's frame (it applies, every client alike) starts, so local draws before it go
/// back; or it ends (C's uicons_cid_probe).
pub fn probe(on: bool) {
    if !live() || STATE.ids_window.get() == 0 {
        return;
    }
    if on {
        rewind();
    } else {
        snapshot();
    }
}
