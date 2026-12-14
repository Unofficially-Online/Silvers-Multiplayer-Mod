//! The density entry: X4's candidate loop calls it through the region camera's stub at 0xee92ff for every
//! candidate; X4's own answer first, then the scan's work on the candidates after it (C's fsc_density).
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use x4::Address;
use x4::c::Opaque;
use x4::data::field_generate_frame as frame;

use super::c_api;
use super::candidates_verify::{Candidate, candidate_verify, density_rejects};
use super::contexts_find::context_mine;
use super::state::STATE;
use super::types::{MIN_CANDIDATES, mode};

/// What the stub passes: the region, X4's position, the stub's rsp (the return address on top) and the loop's
/// r13 (the field whose region and offset X4 has just read; the frame has no slot that still holds it).
pub struct Call {
    /// The region (C's `void *region`).
    pub region: Opaque,
    /// X4's position, as X4's density takes it (C's `float *point`).
    pub point: Opaque,
    /// The same position, for reads.
    pub at: Address,
    /// The stub's rsp.
    pub sp: Address,
    /// The field.
    pub field: Address,
}

/// X4's density for its candidate, after the gate's work on the candidates after it (C's fsc_density).
pub fn density_filter(call: &Call) -> f32 {
    let density = c_api::density_native(call.region, call.point);
    if STATE.mode.get() == mode::OFF
        || STATE.fault.load(Relaxed) != 0
        || call.region.is_null()
        || call.at.is_null()
        || call.sp.is_null()
        || call.field.is_null()
    {
        return density;
    }
    let Some(index) = context_mine() else {
        STATE.contended.fetch_add(1, SeqCst);
        return density;
    };
    let c = &STATE.contexts[index];
    let body = call.sp.offset(frame::proposed::FROM_STUB as usize);
    let count = body.offset(frame::proposed::COUNT).load_plain::<u32>();
    let k = body.offset(frame::proposed::INDEX).load_plain::<u32>();
    c.calls.set(c.calls.get() + 1);
    if count < MIN_CANDIDATES {
        c.small.set(c.small.get() + 1);
        return density;
    }
    // A fill the scan has nothing for (no boundary of ours, another class): its further candidates cost a compare.
    if c.have.get() != 0
        && c.usable.get() == 0
        && c.body.get() == body
        && c.count.get() == count
        && k > c.counter.get()
    {
        let why = c.why.get() as usize;
        c.counter.set(k);
        c.idle.set(c.idle.get() + 1);
        c.idle_by.set_at(why, c.idle_by.at(why) + 1);
        c.idle_out.set_at(why, c.idle_out.at(why) + u64::from(density_rejects(density)));
        return density;
    }
    let region = Address::new(call.region.value());
    candidate_verify(&Candidate { index, region, field: call.field, point: call.at, body, density });
    density
}
