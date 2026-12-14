//! The UI Move and extra UI pass share one scope. The probe borrows this thread for lockstep work
//! inside Move. Its existing runtime_ids_probe bracket takes priority over either entry.
//! X4MP_UI_SCOPE=shadow keeps the old decisions. "scope" uses the new ones. Neither mode is live
//! without the replay's installed Move hook.
use core::sync::atomic::Ordering::{Acquire, Relaxed, Release};

use x4::{AtomicU32, AtomicU64, Row, net, os};

use crate::determinism::attention::view_points::c_api as view;

/// Compare both keys with the original deciding.
const SHADOW: u32 = 1;
/// Use the new key, retaining the other caller tests.
const SCOPE: u32 = 2;
/// Zero before installation, on restore, or for an unrecognised option.
static MODE: AtomicU32 = AtomicU32::new(0);
/// Only the frame thread enters, leaves or consumes a scope.
static OWNER: AtomicU32 = AtomicU32::new(0);
/// Nested Moves and extra passes share the same bracket.
static DEPTH: AtomicU32 = AtomicU32::new(0);
/// Move entries, including those nested inside an extra pass.
static MOVES: AtomicU64 = AtomicU64::new(0);
/// Extra UI pass entries.
static EXTRAS: AtomicU64 = AtomicU64::new(0);
/// Calls in the Move that belonged to the probe.
static PROBES: AtomicU64 = AtomicU64::new(0);
/// UI calls which can take the UI list without searching the allocation site table.
static SHORTCUTS: AtomicU64 = AtomicU64::new(0);
/// Total disagreements, including those on non-UI calls.
static MISMATCH: AtomicU64 = AtomicU64::new(0);

/// The order of the per-fence counters on UI_REPLAY_STATUS.
#[derive(Clone, Copy)]
pub(crate) enum Fence {
    /// UI-driven lazy refresh.
    Lazy,
    /// The UI Move site in the allocation route table.
    Ids,
    /// Slot 6 in the view attention filter (also consulted by animation).
    View,
    /// The Move part of the local capture phase.
    Replay,
}

/// Questions per fence.
static QUERIES: [AtomicU64; 4] = [const { AtomicU64::new(0) }; 4];
/// Differences per fence.
static DIFFERENCES: [AtomicU64; 4] = [const { AtomicU64::new(0) }; 4];

/// Read the switch once, after the replay has checked and installed all its hooks.
pub(super) fn install(thread: u32) {
    restore();
    let mut value = [0; 8];
    let size = net::environment_variable(c"X4MP_UI_SCOPE", &mut value) as usize;
    let mode = match value.get(..size) {
        Some(b"shadow") => SHADOW,
        Some(b"scope") => SCOPE,
        _ => return,
    };
    if thread == 0 || thread != os::thread_id() {
        return;
    }
    for item in QUERIES.iter().chain(&DIFFERENCES).chain([&MOVES, &EXTRAS, &PROBES, &MISMATCH]) {
        item.store(0, Relaxed);
    }
    SHORTCUTS.store(0, Relaxed);
    OWNER.store(thread, Relaxed);
    MODE.store(mode, Release);
}

/// Deactivate before removing the Move hook.
pub(super) fn restore() {
    MODE.store(0, Release);
    OWNER.store(0, Relaxed);
    DEPTH.store(0, Relaxed);
}

/// Start a bracket only for its owning thread. The caller restores the old depth in its existing finally.
pub(crate) fn enter(extra: bool) -> Option<u32> {
    if MODE.load(Acquire) == 0 || OWNER.load(Relaxed) != os::thread_id() {
        return None;
    }
    let count = if extra { &EXTRAS } else { &MOVES };
    count.fetch_add(1, Relaxed);
    Some(DEPTH.fetch_add(1, Relaxed))
}

/// A late finally after restore must not underflow the scope.
pub(crate) fn leave(previous: Option<u32>) {
    if let Some(depth) = previous {
        let _ = DEPTH.compare_exchange(depth + 1, depth, Relaxed, Relaxed);
    }
}

/// Count an ID table scan avoided in scope mode or avoidable in shadow mode.
pub(crate) fn local_ids() {
    SHORTCUTS.fetch_add(1, Relaxed);
}

/// Select only the Move-dependent part of a decision. The closures read the same sample without
/// changing simulation state. A worker or a disabled experiment always runs the original alone.
pub(crate) fn decide<T: PartialEq>(
    fence: Fence,
    original: impl FnOnce() -> T,
    scoped: impl FnOnce(bool) -> T,
) -> T {
    let mode = MODE.load(Acquire);
    if mode == 0 || OWNER.load(Relaxed) != os::thread_id() {
        return original();
    }
    let inside = DEPTH.load(Relaxed) != 0;
    let probe = inside && view::probe_frame() != 0;
    if probe {
        PROBES.fetch_add(1, Relaxed);
    }
    QUERIES[fence as usize].fetch_add(1, Relaxed);
    let next = scoped(inside && !probe);
    if mode == SCOPE {
        return next;
    }
    let old = original();
    if old != next {
        DIFFERENCES[fence as usize].fetch_add(1, Relaxed);
        MISMATCH.fetch_add(1, Relaxed);
    }
    old
}

/// Append the counters only while enabled. Per-fence fields are lazy / IDs / view / replay.
pub(super) fn status(row: &mut Row<'_>) {
    let mode = MODE.load(Acquire);
    if mode == 0 {
        return;
    }
    row.text("ui_scope", if mode == SHADOW { "shadow" } else { "scope" });
    row.u64("ui_moves", MOVES.load(Relaxed));
    row.u64("ui_extra", EXTRAS.load(Relaxed));
    row.u64("ui_probe", PROBES.load(Relaxed));
    row.u64("ui_id_shortcuts", SHORTCUTS.load(Relaxed));
    for (key, list) in [("ui_queries", &QUERIES), ("ui_diff", &DIFFERENCES)] {
        row.key(key);
        for (i, value) in list.iter().enumerate() {
            if i != 0 {
                row.append_text("/");
            }
            row.append_u64(value.load(Relaxed));
        }
    }
    row.u64("ui_mismatch", MISMATCH.load(Relaxed));
}
