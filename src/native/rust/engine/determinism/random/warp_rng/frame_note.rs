//! The gate poster's construction, for the step trace's watched ships (diagnostic): the stack bytes below its
//! transform and, under 'observe' with GetTransformRelativeTo pinned, five positions asked on its thread at
//! its time (these calls only read: the poster has just made the same request). Keyed by the event like the
//! poster note; only a watched listener's dispatch takes it.
use x4::c::Opaque;
use x4::data::{component, thread_state};
use x4::{Address, Ordering, gate, image, tls};

use super::c_api;
use super::poster_note::poster_slot;
use super::state::STATE;
use super::types::{
    Aligned, FRAME_BYTES, FRAMES, FrameNote, GTRT, GtrtFn, IDS, KEY_NONE, KEY_SAVED, OBSERVE, RELS,
    TRANSFORM_BYTES,
};

/// The frame table's slot of an event.
fn frame_slot(event: usize) -> usize {
    (poster_slot(event) as usize) & (FRAMES - 1)
}

/// GetTransformRelativeTo: the test's, or X4's.
pub fn gtrt() -> GtrtFn {
    match STATE.gtrt_override.get() {
        Some(test) => test,
        None => image::address(GTRT).as_c_fn::<GtrtFn>().expect("warp_rng: GetTransformRelativeTo"),
    }
}

/// `object`'s live parent (NULL when unreadable or none).
pub fn parent_of(object: Address) -> Address {
    object.offset(component::PARENT.offset).read::<Address>().unwrap_or(Address::NULL)
}

/// The thread's game time, read guarded through the TEB's slot array (C's WR_NOW).
fn thread_now() -> f64 {
    let slots = tls::slot_array();
    if slots.is_null() {
        return 0.0;
    }
    let block = slots.read::<Address>().unwrap_or(Address::NULL);
    if block.is_null() {
        return 0.0;
    }
    block.offset(thread_state::GAME_TIME).read::<f64>().unwrap_or(0.0)
}

/// `a`'s position relative to `b` at `time`: the answer's first 16 bytes.
fn relative(g: GtrtFn, a: Address, b: Address, time: f64) -> [u8; 16] {
    let mut out = Aligned([0; TRANSFORM_BYTES]);
    let into = Opaque::of_value(out.0.as_mut_ptr() as usize);
    g(Opaque::of_value(a.value()), into, time, Opaque::of_value(b.value()), 0);
    let mut first = [0u8; 16];
    first.copy_from_slice(&out.0[..16]);
    first
}

/// The positions of FrameNote.rel, for the step trace's listed ship only (C's wr_frame_rel).
fn frame_rel(note: &mut FrameNote) {
    let [ship, gate_object] = STATE.regs.get().map(|r| Address::new(r.value()));
    if STATE.mode.get() != OBSERVE || STATE.gtrt_ok.get() == 0 || ship.is_null() || gate_object.is_null() {
        return;
    }
    let runtime = ship.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0);
    if runtime == 0 {
        return;
    }
    let mut klass = KEY_NONE;
    let key = c_api::world_identity_key(runtime, &mut klass);
    if key == 0 || klass != KEY_SAVED || !c_api::st_key_watched(key) {
        return;
    }
    let time = thread_now();
    let g = gtrt();
    let ship_parent = parent_of(ship);
    let ship_grand = if ship_parent.is_null() { Address::NULL } else { parent_of(ship_parent) };
    let gate_parent = parent_of(gate_object);
    let gate_grand = if gate_parent.is_null() { Address::NULL } else { parent_of(gate_parent) };
    let pairs: [(Address, Address); RELS] = [
        (ship, gate_object),
        (ship, ship_parent),
        (gate_object, gate_parent),
        (ship, ship_grand),
        (gate_object, gate_grand),
    ];
    let who: [Address; IDS] = [ship, gate_object, ship_parent, gate_parent, ship_grand, gate_grand];
    for (id, object) in note.ids.iter_mut().zip(who) {
        if !object.is_null() {
            *id = object.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(*id);
        }
    }
    for (i, (a, b)) in pairs.into_iter().enumerate() {
        if a.is_null() || b.is_null() {
            continue;
        }
        note.rel[i] = relative(g, a, b, time);
        note.rel_mask |= 1 << i;
    }
}

/// The gate poster's construction while the step trace lists ships: its frame noted (C's wr_frame_note).
pub fn note(event: usize, transform: Address) {
    if event == 0
        || transform.is_null()
        || STATE.frame_ok.get() == 0
        || STATE.active.load(Ordering::SeqCst) == 0
        || !c_api::st_watching()
    {
        return;
    }
    let mut note = FrameNote::ZERO;
    note.event = event;
    note.tick = gate::tick();
    if !Address::new(transform.value().wrapping_sub(FRAME_BYTES)).read_into(&mut note.bytes) {
        return;
    }
    frame_rel(&mut note);
    let slot = frame_slot(event);
    STATE.poster_lock.with_exclusive(|| STATE.frames.set_at(slot, note));
    STATE.framed.fetch_add(1, Ordering::SeqCst);
}

/// The event's frame note, taken once (C's wr_take_frame).
pub fn take(event: usize) -> Option<FrameNote> {
    if event == 0 {
        return None;
    }
    let slot = frame_slot(event);
    STATE.poster_lock.with_exclusive(|| {
        let note = STATE.frames.at(slot);
        if note.event != event {
            return None;
        }
        STATE.frames.set_at(slot, FrameNote::ZERO);
        Some(note)
    })
}
