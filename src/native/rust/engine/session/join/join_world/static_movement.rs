//! The join's saver of the wreck parts' static movement controllers (session/join/join_world/capture/
//! objects_2.h, SMOV): the save writes none, so a joiner's drifting wreck engine or a tower built during the
//! session lost its controller. The capture takes the controller's transform of every engine with a static
//! controller and of every part under a decelerating parent, sorted by C's qsort and kept once per key. The
//! admission writes the transform into the joiner's static controller; where the object has none it builds
//! one as X4's constructor does and hands it to the object's own setter. Every X4 read goes through the
//! join's reader. C owns the byte writer, the replaceable allocator, the setter, the
//! refusal's text and every counter (the JOIN status row reads them by name).
use x4::Address;
use x4::c::*;
use x4::image;

use super::c_api::{self, Tables};
use super::health_read::read_in_place;
use super::objects_reset::ENGR_VTABLE;
use super::records::*;
use super::solver_capture::PARENT;

/// An object's movement controller (C's JOIN_SMOV_CTL).
pub const SMOV_CTL: usize = 0x200;
/// A static controller's transform (C's JOIN_SMOV_XF).
pub const SMOV_XF: usize = 0x10;
/// The class U::StaticMovementController (C's JOIN_SMOV_STATIC_VT).
pub const SMOV_STATIC_VT: u32 = 0x2a3_4b38;
/// The class U::LinearDecelerationController (C's JOIN_SMOV_LINDEC_VT).
pub const SMOV_LINDEC_VT: u32 = 0x2c3_f5f0;
/// The constructor's vbtable (C's JOIN_SMOV_VBTABLE).
pub const SMOV_VBTABLE: u32 = 0x2a3_4cf8;
/// The constructor chain's first virtual base table (C's JOIN_SMOV_VB0) ...
pub const SMOV_VB0: u32 = 0x2a3_4938;
/// ... its first vtable (C's JOIN_SMOV_VT0) ...
pub const SMOV_VT0: u32 = 0x2a3_4970;
/// ... the second virtual base table (C's JOIN_SMOV_VB1) ...
pub const SMOV_VB1: u32 = 0x2a3_4b00;
/// ... and the last (C's JOIN_SMOV_VB2).
pub const SMOV_VB2: u32 = 0x2a3_4cc8;
/// The setter's slot in the object's vtable (C's JOIN_SMOV_SETTER).
pub const SMOV_SETTER: usize = 0x19e8;
/// The part's byte the setter refuses while the game runs (C's JOIN_SMOV_PART_FLAG).
pub const SMOV_PART_FLAG: usize = 0xd0;
/// The byte that turns the setter's checks on, 0 while a save loads (C's JOIN_SMOV_RUNNING).
pub const SMOV_RUNNING: u32 = 0x2f4_b9bc;
/// A made controller's size.
const SMOV_SIZE: usize = 0x60;
/// The made controller's virtual base pointer.
const SMOV_VB_AT: usize = 0x50;
/// The constructor's vbtable pointer.
const SMOV_VBTABLE_AT: usize = 8;

/// `counter` one higher.
fn add(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// SMOV records' order: by portable key (C's join_smov_cmp).
pub fn smov_order(a: &SmovRecord, b: &SmovRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// `o`'s movement controller (null when it has none) or nothing when the read fails.
fn controller(o: Address) -> Option<Address> {
    c_api::reader().read::<usize>(o.offset(SMOV_CTL)).map(Address::new)
}

/// `o`'s controller is of the class `rva` (C's join_smov_kind).
pub fn smov_kind(o: Address, rva: u32) -> bool {
    if o.is_null() {
        return false;
    }
    let Some(c) = controller(o).filter(|c| !c.is_null()) else {
        return false;
    };
    c_api::reader().read::<usize>(c) == Some(image::address(rva).value())
}

/// An engine with a static controller or a part under a decelerating parent: its controller's transform.
fn smov_read(o: Address, portable: u64) -> Option<SmovRecord> {
    let reader = c_api::reader();
    if !smov_kind(o, SMOV_STATIC_VT) {
        return None;
    }
    let c = controller(o)?;
    let vt = reader.read::<usize>(o)?;
    if vt != image::address(ENGR_VTABLE).value() {
        let parent = reader.read::<usize>(o.offset(PARENT))?;
        if !smov_kind(Address::new(parent), SMOV_LINDEC_VT) {
            return None;
        }
    }
    let mut r = SmovRecord { portable, xf: [0; 64] };
    reader.read_into(c.offset(SMOV_XF), &mut r.xf).then_some(r)
}

/// SMOV: every keyed engine with a static controller and every part under a decelerating wreck: its
/// controller's transform, sorted, once per key; a full table ends it unsorted (C's join_capture_smov).
pub fn capture_smov(t: Tables) {
    let mut cap = 0u32;
    for i in 0..t.id_count() {
        let (runtime, portable) = t.id(i);
        if portable == 0 {
            continue;
        }
        let Some(r) = smov_read(c_api::object(runtime), portable) else {
            continue;
        };
        if !t.push_smov(&mut cap, &r) {
            return;
        }
    }
    if t.smov_count() > 1 {
        t.sort_smov();
    }
    let records = t.smov_mut();
    let (mut k, mut i) = (0usize, 0usize);
    while i < records.len() {
        if k == 0 || records[k - 1].portable != records[i].portable {
            records[k] = records[i];
            k += 1;
        }
        i += 1;
    }
    t.set_smov_count(k as u32);
}

/// The image address of `rva`, as the bytes a made controller holds.
fn image_word(rva: u32) -> [u8; 8] {
    (image::address(rva).value() as u64).to_le_bytes()
}

/// A static movement controller holding `xf`, built as X4's constructor builds it (the chain's stores in its
/// order); null when there is no memory (C's join_smov_make).
pub fn smov_make(xf: &[u8; 64]) -> Address {
    let made = c_api::smov_alloc();
    if made.is_null() {
        return made;
    }
    let p = slice_mut(made.as_c(), SMOV_SIZE);
    p.fill(0);
    p[SMOV_VBTABLE_AT..SMOV_VBTABLE_AT + 8].copy_from_slice(&image_word(SMOV_VBTABLE));
    p[SMOV_VB_AT..SMOV_VB_AT + 8].copy_from_slice(&image_word(SMOV_VB0));
    p[..8].copy_from_slice(&image_word(SMOV_VT0));
    p[SMOV_VB_AT..SMOV_VB_AT + 8].copy_from_slice(&image_word(SMOV_VB1));
    p[..8].copy_from_slice(&image_word(SMOV_STATIC_VT));
    p[SMOV_VB_AT..SMOV_VB_AT + 8].copy_from_slice(&image_word(SMOV_VB2));
    p[SMOV_XF..SMOV_XF + 64].copy_from_slice(xf);
    made
}

/// The setter of `o`'s class, or nothing when its class or the slot cannot be read.
fn setter(o: Address) -> Option<usize> {
    let reader = c_api::reader();
    let vt = reader.read::<usize>(o).filter(|&vt| vt != 0)?;
    reader.read::<usize>(Address::new(vt).offset(SMOV_SETTER)).filter(|&set| set != 0)
}

/// A controller made for `o` with `r`'s transform and handed to its setter (the part's flag byte at 0 around
/// the call); refusals counted as other with their reason.
fn smov_create(o: Address, r: &SmovRecord) {
    if !movement_pins() {
        c_api::smov_why(c"pins");
        add(&c_api::smov_other);
        return;
    }
    let Some(set) = setter(o) else {
        c_api::smov_why(c"setter");
        add(&c_api::smov_other);
        return;
    };
    // X4's setter destroys a static controller at the identity: x goes in nudged, the transform after
    let mut xf = r.xf;
    if f32::from_le_bytes([xf[0], xf[1], xf[2], xf[3]]) == 0.0 {
        xf[..4].copy_from_slice(&1e-20f32.to_le_bytes());
    }
    let made = smov_make(&xf);
    if made.is_null() {
        c_api::smov_why(c"memory");
        add(&c_api::smov_other);
        return;
    }
    // a failed read may leave part of a byte written, as C's
    let reader = c_api::reader();
    let (mut flag, mut running) = (0u8, 0u8);
    let _ = read_in_place(reader, o.offset(SMOV_PART_FLAG), &mut flag);
    let _ = read_in_place(reader, image::address(SMOV_RUNNING), &mut running);
    if flag != 0 {
        let _ = c_api::poke(o.offset(SMOV_PART_FLAG), &[0]);
    }
    c_api::smov_set(set, o, made);
    if flag != 0 {
        let _ = c_api::poke(o.offset(SMOV_PART_FLAG), &[flag]);
    }
    if controller(o) == Some(made) {
        let _ = c_api::poke(made.offset(SMOV_XF), &r.xf);
        add(&c_api::smov_created);
    } else {
        c_api::smov_not_set(flag, running);
        add(&c_api::smov_other);
    }
}

/// The SMOV admission: the session's transform written into the joiner's static controller, a controller
/// made where the object has none (C's join_admit_smov).
pub fn admit_smov(s: Tables, mine: Tables) {
    let counters = [&c_api::smov_created, &c_api::smov_written, &c_api::smov_equal, &c_api::smov_other];
    for counter in counters.into_iter().chain([&c_api::smov_missing]) {
        counter.set(0);
    }
    c_api::smov_why(c"-");
    for r in s.smov() {
        let o = c_api::object(c_api::runtime_of(mine, r.portable));
        let c = if o.is_null() { None } else { controller(o) };
        let Some(c) = c else {
            add(&c_api::smov_missing);
            continue;
        };
        if c.is_null() {
            smov_create(o, r);
            continue;
        }
        if !smov_kind(o, SMOV_STATIC_VT) {
            add(&c_api::smov_other); // another kind: not ours to replace
            continue;
        }
        let written = c_api::poke(c.offset(SMOV_XF), &r.xf) != 0;
        add(if written { &c_api::smov_written } else { &c_api::smov_equal });
    }
}

/// Publish the allocator only after all checks pass. A test allocator takes precedence on every call.
pub fn movement_pins() -> bool {
    static DONE: x4::Flag = x4::Flag::new(false);
    static OK: x4::Flag = x4::Flag::new(false);
    if c_api::smov_pinned_c() != 0 {
        return true;
    }
    if !DONE.is_set() {
        DONE.set(true);
        OK.set(super::x4_needs::movement_pins_match());
        if OK.is_set() {
            c_api::bind_smov_allocator_c();
        }
    }
    OK.is_set()
}
