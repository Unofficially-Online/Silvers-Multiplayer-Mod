//! Keep the generator state and last error across normal return and unwind.
use x4::c::{c_uint, flag};
use x4::guard::{Flow, finally_flow};
use x4::image::IMAGE_SPAN;
use x4::os::{last_error, set_last_error};

use super::c_api::{self, SpawnScope};
use super::types::{CHAIN_FRAMES, CHAIN_KEPT, GenerateFn, SPAWN_SCOPE_WORDS};

/// Room for C's spawn_rng_scope (the neighbour's record; spawn_rng_begin fills all of it).
#[repr(C, align(16))]
struct SpawnRoom([u64; SPAWN_SCOPE_WORDS]);

impl SpawnRoom {
    /// The room as C's `spawn_rng_scope *`.
    fn scope(&mut self) -> *mut SpawnScope {
        debug_assert!(c_api::spawn_scope_bytes() <= size_of::<Self>(), "spawn_rng_scope outgrew its room");
        (&raw mut self.0).cast::<SpawnScope>()
    }
}

/// The 9.00 RVA of `address` when it lies in X4's image (C's `a >= image && X4R(a) < 0x6fa9000`), else None.
fn image_rva(address: usize) -> Option<u32> {
    if address < c_api::image_base() {
        return None;
    }
    let rva = c_api::rva_of(address);
    (rva < IMAGE_SPAN as usize).then_some(rva as u32)
}

/// The first CHAIN_KEPT image frames above the call site `caller` into the spawn scope: which of the job
/// spawn's callers it was. Frames outside the image (ours) are passed over.
fn chain_note(scope: *mut SpawnScope, caller: usize) {
    let mut frames = [x4::c::Opaque::NULL; CHAIN_FRAMES];
    let n = usize::from(c_api::unwind_capture(&mut frames)).min(CHAIN_FRAMES);
    let mut kept: c_uint = 0;
    let mut past = false;
    for frame in &frames[..n] {
        if kept >= CHAIN_KEPT {
            break;
        }
        let address = frame.value();
        let Some(rva) = image_rva(address) else {
            continue;
        };
        if !past {
            past = address == caller;
            continue;
        }
        c_api::spawn_chain_set(scope, kept, rva);
        kept += 1;
    }
}

/// Call the original once with the explicit generator state inside the spawn scope.
#[allow(clippy::too_many_arguments)]
pub fn generate(
    original: GenerateFn,
    caller: usize,
    a: usize,
    b: usize,
    c: usize,
    d: usize,
    e: u8,
    f: usize,
    g: usize,
    h: c_uint,
    i: u8,
    j: u8,
) -> usize {
    let mut room = SpawnRoom([0; SPAWN_SCOPE_WORDS]);
    let spawn = room.scope();
    // native_gate_spawn_rng: g is the caller's explicit generator state.
    let error = last_error();
    c_api::spawn_begin(g, spawn);
    set_last_error(error);
    // The call site tells job, god and script spawns apart.
    c_api::spawn_site_set(spawn, image_rva(caller).map_or(0, u64::from));
    if c_api::spawn_active(spawn) {
        chain_note(spawn, caller);
    }
    finally_flow(
        || Flow::Done(original(a, b, c, d, e, f, g, h, i, j)),
        |abnormal| {
            let error = last_error();
            c_api::spawn_end(spawn, flag(!abnormal));
            set_last_error(error);
        },
    )
}
