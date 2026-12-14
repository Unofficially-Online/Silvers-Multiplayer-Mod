//! What the C unit sees of world nav while C code still reads it (tools/dev/rust_shell.py).
use x4::c::*;
use x4::{Address, CText, Cell};

use super::types::{Links, PendingState};
use super::{
    BANK_BYTES, MOTION_BYTES, RAW_BYTES, Snapshot, TIMING_BYTES, references_resolve, snapshot_capture,
    snapshot_encode, snapshot_take,
};

/// The caller's snapshot (C writes it first: NULL ends the process as C's fault would).
fn snapshot_out<'a>(snapshot: *mut Snapshot) -> &'a mut Snapshot {
    slice_mut(snapshot, 1).first_mut().expect("snapshot")
}

/// The caller's reason variable, written at each check as C writes `*why` (NULL ends the process).
fn why_of<'a>(why: *mut *const c_char) -> &'a Cell<CText> {
    refer(why.cast_const().cast::<Cell<CText>>()).expect("why")
}

/// One of the caller's preimage buffers of `N` bytes (C writes it: NULL ends the process).
fn preimage<'a, const N: usize>(at: *mut u8) -> &'a mut [u8; N] {
    slice_mut(at, N).try_into().expect("preimage")
}

x4::c_api! {
    module "session/world_nav" prefix x4wnav;
    functions {
        fn world_nav_take(reader: Option<extern "C" fn(*const void, *mut void, usize) -> c_int>, image_base: usize, object: usize, controller: usize, runtime: u64,
                          s: *mut Snapshot, why: *mut *const c_char) -> c_int =
            flag(snapshot_take(Reader(reader), Address::new(image_base), Address::new(object),
                               Address::new(controller), runtime, snapshot_out(s), why_of(why)));
        fn world_nav_resolve(s: *mut Snapshot, resolve: Option<extern "C" fn(u64) -> u64>) =
            references_resolve(snapshot_out(s), resolve);
        fn world_nav_capture(reader: Option<extern "C" fn(*const void, *mut void, usize) -> c_int>, resolve: Option<extern "C" fn(u64) -> u64>, image_base: usize,
                             object: usize, controller: usize, runtime: u64, s: *mut Snapshot,
                             why: *mut *const c_char) -> c_int =
            flag(snapshot_capture(Reader(reader), resolve, Address::new(image_base), Address::new(object),
                                  Address::new(controller), runtime, snapshot_out(s), why_of(why)));
        fn world_nav_encode(s: *const Snapshot, timing: *mut u8, motion: *mut u8, raw: *mut u8,
                            flags: *mut c_uint) =
            snapshot_encode(refer(s).expect("snapshot"), preimage(timing), preimage(motion), preimage(raw),
                            refer(flags.cast_const().cast::<Cell<u32>>()));
    }
    constants {
        WORLD_NAV_BANK_BYTES = BANK_BYTES;
        WORLD_NAV_RAW_BYTES = RAW_BYTES;
        WORLD_NAV_TIMING_BYTES = TIMING_BYTES;
        WORLD_NAV_MOTION_BYTES = MOTION_BYTES;
        WORLD_NAV_NULL = PendingState::NULL.value();
        WORLD_NAV_SAVED = PendingState::SAVED.value();
        WORLD_NAV_UNKNOWN = PendingState::UNKNOWN.value();
    }
    layouts {
        type world_nav_links = Links { object: object, object_vtable: object_vtable, controller: controller,
            vtable: vtable, owner: owner, slots: slots, params: params, agent: agent, commands: commands,
            pending: pending, agent_owner: agent_owner, runtime: runtime, attention: attention, read: read,
            write: write };
        type world_nav_snapshot = Snapshot { links: links, nav: nav, banks: banks, pending: pending,
            saved: saved, bank_saved: bank_saved, states: states };
    }
}
