//! The six patched calls: who holds each, the stub page's bytes, the pins (each pinned range hashed with X4's own
//! displacements put back where ours stand), and the tick check (C: sorder_stub, sorder_rel_to,
//! sorder_call_state, sorder_pins_ok, sorder_stubs_owned, sorder_owned, sorder_check).
use x4::data::asset_load_thread::proposed::function::LOOP;
use x4::data::asset_manager::proposed::pin::{GET_ASSET_WHOLE, QUEUE_LOAD_WHOLE};
use x4::data::collision_file_cache::proposed::pin::{
    BUILDER_REQUEST_CALLS, REQUEST_MESH_FILE_WHOLE, REQUEST_SHAPE_FILE_WHOLE,
};
use x4::data::jolt_body_interface::proposed::pin::NOTIFY_SHAPE_CHANGED_WHOLE;
use x4::data::jolt_mutable_compound_shape::proposed::pin::{
    ADD_SHAPE_WHOLE, CALCULATE_SUB_SHAPE_BOUNDS_WHOLE, REMOVE_SHAPE_WHOLE,
};
use x4::data::physics_body_record::proposed::pin::{APPLY_READY_REQUESTS, APPLY_SHAPE};
use x4::data::physics_scene::proposed::pin::{STEP_PREPASS_CALL, STEP_PREPASS_WHOLE, STEP_WRITE_BACK_SYNC};
use x4::data::physics_system::proposed::function::{READY_MESH_FILE, READY_SHAPE_FILE};
use x4::facts::Function;
use x4::image::address;
use x4::{Address, Ordering};

use super::c_api::target_code;
use super::fail;
use super::keep_set::layout_ok;
use super::state::STATE;
use super::types::{CALL_BYTES, CALL_OPCODE, CALLS, STUB_JUMP, STUB_STRIDE, STUB_TARGET_AT, SYNC, WAIT};

/// The pins of every mode: the apply, its caller, AddShape, RemoveShape, the bounds, NotifyShapeChanged.
const BASE_PINS: [&Function; 6] = [
    &APPLY_SHAPE,
    &APPLY_READY_REQUESTS,
    &ADD_SHAPE_WHOLE,
    &REMOVE_SHAPE_WHOLE,
    &CALCULATE_SUB_SHAPE_BOUNDS_WHOLE,
    &NOTIFY_SHAPE_CHANGED_WHOLE,
];
/// The pins of 'wait' and 'sync': the pre-pass, the two ready lists, Scene::Step's call and the write-back flag.
const WAIT_PINS: [&Function; 5] =
    [&STEP_PREPASS_WHOLE, &READY_SHAPE_FILE, &READY_MESH_FILE, &STEP_PREPASS_CALL, &STEP_WRITE_BACK_SYNC];
/// The pins of 'sync': the two lookups, GetAssetIntern, the builder's calls, the load queue, the loader's loop.
const SYNC_PINS: [&Function; 6] = [
    &REQUEST_SHAPE_FILE_WHOLE,
    &REQUEST_MESH_FILE_WHOLE,
    &GET_ASSET_WHOLE,
    &BUILDER_REQUEST_CALLS,
    &QUEUE_LOAD_WHOLE,
    &LOOP,
];

/// Stub `i` on the stub page (C's sorder_stub).
pub fn stub(i: usize) -> Address {
    STATE.stubs.get().offset(STUB_STRIDE * i)
}

/// The rel32 call `i` needs to reach `target` (C's sorder_rel_to: the difference cut to 32 bits).
pub fn rel_to(i: usize, target: Address) -> i32 {
    let end = address(STATE.calls.at(i).rva).value() as isize + CALL_BYTES as isize;
    (target.value() as isize).wrapping_sub(end) as i32
}

/// X4's callee of call `i`.
fn original_of(i: usize) -> Address {
    address(STATE.calls.at(i).target)
}

/// Call `i`: 0 X4's, 1 ours (its stub), -1 anything else (C's sorder_call_state).
pub fn call_state(i: usize) -> i32 {
    let now = address(STATE.calls.at(i).rva).read::<[u8; 5]>();
    let Some(now) = now.filter(|bytes| bytes[0] == CALL_OPCODE) else {
        return -1;
    };
    let d = i32::from_le_bytes([now[1], now[2], now[3], now[4]]);
    if d == rel_to(i, original_of(i)) {
        return 0;
    }
    if !STATE.stubs.get().is_null() && d == rel_to(i, stub(i)) { 1 } else { -1 }
}

/// The pins of the armed mode, in C's order.
fn pins_of_mode() -> impl Iterator<Item = &'static Function> {
    let mode = STATE.mode.get();
    let waits = if mode >= WAIT { WAIT_PINS.len() } else { 0 };
    let syncs = if mode == SYNC { SYNC_PINS.len() } else { 0 };
    BASE_PINS.into_iter().chain(WAIT_PINS.into_iter().take(waits)).chain(SYNC_PINS.into_iter().take(syncs))
}

/// Every pin of the mode holds X4's bytes, our calls read as X4's (C's sorder_pins_ok).
pub fn pins_ok() -> bool {
    pins_of_mode().all(pin_ok)
}

/// One pinned range copied, X4's displacement put in where a patched call stands, and hashed.
fn pin_ok(pin: &'static Function) -> bool {
    let (rva, size) = (pin.rva, pin.size);
    STATE.pin_copy.with_mut(|copy| {
        if size as usize > copy.len() || !address(rva).read_into(&mut copy[..size as usize]) {
            return false;
        }
        for i in 0..CALLS {
            let at = STATE.calls.at(i).rva;
            if at < rva || at + CALL_BYTES > rva + size {
                continue;
            }
            if call_state(i) < 0 {
                return false;
            }
            let d = rel_to(i, original_of(i)).to_le_bytes();
            let from = (at - rva + 1) as usize;
            copy[from..from + 4].copy_from_slice(&d);
        }
        x4::mem::hash_ok(&copy[..size as usize], pin.sha())
    })
}

/// Every stub on the page jumps to its hook (C's sorder_stubs_owned).
pub fn stubs_owned() -> bool {
    (0..CALLS).all(|i| {
        let Some(target) = stub(i).offset(STUB_TARGET_AT).read::<usize>() else {
            return false;
        };
        target == target_code(i).address().value()
            && stub(i).load_plain::<u8>() == STUB_JUMP[0]
            && stub(i).offset(1).load_plain::<u8>() == STUB_JUMP[1]
    })
}

/// Every call we patched still holds our stub, and the stubs are ours (C's sorder_owned).
pub fn owned() -> bool {
    if !STATE.installed.is_set() {
        return true;
    }
    let done = STATE.done.get();
    if (0..CALLS).any(|i| done & (1 << i) != 0 && call_state(i) != 1) {
        return false;
    }
    stubs_owned()
}

/// The tick check: no failure, our calls and stubs, the pins, no removal waiting for its append, keep's layout;
/// false (counted with the reason) stops the gate with reason 135 (C's sorder_check).
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let why = if !owned() {
        Some(c"site_changed")
    } else if !pins_ok() {
        Some(c"block_changed")
    } else if STATE.current.get().pending != 0 {
        Some(c"removal_unpaired")
    } else if STATE.mode.get() == SYNC && STATE.files.keep_on.is_set() && !layout_ok() {
        Some(c"keep_layout")
    } else {
        None
    };
    match why {
        Some(why) => fail(why),
        None => true,
    }
}
