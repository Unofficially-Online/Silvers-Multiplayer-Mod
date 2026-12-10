//! Everything the userdata view keeps besides the kept C shadow and export table, in C's statics' types (tests
//! and the kept C part reach them by C name). Owner: the UI thread (arming, the exports, the join's documents,
//! the status); the gate tick reads `installed`.
use core::ffi::c_char;

use x4::{AtomicI64, CText, Cell};

use super::c_api::{DocRemoveFn, DocSetFn, GetFn, SetExportFn};
use super::types::{LAST_SIM_BYTES, STATE_BYTES};

/// The userdata view's state (C's udv_* statics).
#[repr(C, align(16))]
pub struct State {
    /// The view is armed (udv_armed).
    pub armed: Cell<i32>,
    /// Our three export entries are in X4's table (udv_installed).
    pub installed: Cell<i32>,
    /// Why the last arming was refused, "armed", "entry_changed" or "restored" (udv_why).
    pub why: Cell<CText>,
    /// X4's calls the view makes: set at the arming (tests set their own).
    pub calls: Calls,
    /// The counts (Interlocked).
    pub counts: Counts,
    /// The last simulation key a menu wrote (udv_last_sim).
    pub last_sim: Cell<[c_char; LAST_SIM_BYTES]>,
    /// gate.userdata_state's text (lua_userdata_state's static out).
    pub state_text: Cell<[u8; STATE_BYTES]>,
}

/// X4's functions the view calls through pointers.
#[repr(C)]
pub struct Calls {
    /// X4's GetUserData export (udv_get_orig).
    pub get: Cell<Option<GetFn>>,
    /// X4's GetUserDataSigned export (udv_get_signed_orig).
    pub get_signed: Cell<Option<GetFn>>,
    /// X4's SetUserData export (udv_set_orig).
    pub set: Cell<Option<SetExportFn>>,
    /// X4's MD set of a document key (udv_doc_set; tests substitute).
    pub doc_set: Cell<Option<DocSetFn>>,
    /// X4's MD remove of a document key (udv_doc_remove; tests substitute).
    pub doc_remove: Cell<Option<DocRemoveFn>>,
}

/// The status row's counts (volatile LONG64, Interlocked).
#[repr(C)]
pub struct Counts {
    /// Keys moved out of X4's documents at the arming (udv_moved).
    pub moved: AtomicI64,
    /// Menu writes kept in the shadow (udv_ui_writes).
    pub ui_writes: AtomicI64,
    /// Menu reads (udv_ui_reads).
    pub ui_reads: AtomicI64,
    /// Menu reads the shadow answered (udv_shadow_hits).
    pub shadow_hits: AtomicI64,
    /// Menu writes of a key MD reads (udv_sim_writes).
    pub sim_writes: AtomicI64,
    /// Writes refused with the shadow full (udv_full).
    pub full: AtomicI64,
    /// Keys set into a joiner's documents (udv_restored_keys).
    pub restored_keys: AtomicI64,
    /// Keys removed from a joiner's documents (udv_restore_removed).
    pub restore_removed: AtomicI64,
    /// Keys written into the join package (udv_saved_keys).
    pub saved_keys: AtomicI64,
}

/// The one instance.
pub static STATE: State = State {
    armed: Cell::new(0),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    calls: Calls {
        get: Cell::new(None),
        get_signed: Cell::new(None),
        set: Cell::new(None),
        doc_set: Cell::new(None),
        doc_remove: Cell::new(None),
    },
    counts: Counts {
        moved: AtomicI64::new(0),
        ui_writes: AtomicI64::new(0),
        ui_reads: AtomicI64::new(0),
        shadow_hits: AtomicI64::new(0),
        sim_writes: AtomicI64::new(0),
        full: AtomicI64::new(0),
        restored_keys: AtomicI64::new(0),
        restore_removed: AtomicI64::new(0),
        saved_keys: AtomicI64::new(0),
    },
    last_sim: Cell::new([0; LAST_SIM_BYTES]),
    state_text: Cell::new([0; STATE_BYTES]),
};
