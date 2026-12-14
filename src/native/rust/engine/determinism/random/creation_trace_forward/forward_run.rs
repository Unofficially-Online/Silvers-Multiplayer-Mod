//! The bodies of the nine entries X4 calls (C's creation_generate .. creation_post): each gets X4's arguments
//! and the return address `ret` (the call site), opens a trace record, calls X4's original exactly once with
//! the same arguments (through its thunk slot, or the event function itself) and closes the record. A fault
//! in the original aborts the record and goes on unwinding; the thread's last error is kept around every
//! record call.
use x4::Address;
use x4::c::c_uint;
use x4::data::event_source;
use x4::facts::CFn;
use x4::guard::{Flow, finally_flow};

use super::c_api;
use super::calls_record;
use super::scoped_run;
use super::types::{
    AgentFn, EventQueryFn, GenerateFn, InitializeFn, NavigationFn, PilotFn, PostFn, RandomFn, SetterFn,
    answer, kind, thunk_slot,
};

/// The original of the call of `kind`: its thunk slot (X4's moved entry bytes and the jump back) as type `F`.
fn slot_original<F: CFn>(kind: u32) -> F {
    c_api::thunk_slot(thunk_slot(kind)).as_c_fn::<F>().expect("creation trace: the thunk page")
}

/// X4's event function at 9.00 RVA `rva` as type `F`.
fn event_original<F: CFn>(rva: u32) -> F {
    c_api::image_function(rva).as_c_fn::<F>().expect("creation trace: the image")
}

/// A void call's record answer.
fn no_answer(_: &()) -> (u64, u32) {
    (0, answer::NONE)
}

/// A pointer's or integer's record answer.
fn word_answer(result: &usize) -> (u64, u32) {
    (*result as u64, answer::WORD)
}

/// A float's record answer: its bits.
fn float_answer(result: &f32) -> (u64, u32) {
    (u64::from(result.to_bits()), answer::FLOAT)
}

/// A byte's record answer.
fn byte_answer(result: &u8) -> (u64, u32) {
    (u64::from(*result), answer::BYTE)
}

/// One traced call: the record of `kind` opened, `call` run once (the registry told first when `registry`),
/// the record closed with `close`'s answer; aborted when `call` unwinds.
fn forward<R: Default>(
    kind: u32,
    caller: usize,
    args: &[u64],
    registry: bool,
    call: impl FnOnce() -> R,
    close: impl FnOnce(&R) -> (u64, u32),
) -> R {
    let index = calls_record::begin(kind, caller, args);
    finally_flow(
        || {
            if registry {
                c_api::registry_trace(index, 0);
            }
            let result = call();
            let (bits, held) = close(&result);
            calls_record::end(index, bits, held);
            Flow::Done(result)
        },
        |abnormal| {
            if abnormal {
                calls_record::abort(index);
            }
        },
    )
}

/// ShipGenerator::Generate (thunk slot 3072): also the ship-loadout key's hook (scoped_run::generate).
#[allow(clippy::too_many_arguments)]
pub extern "C" fn generate(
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
    ret: Address,
) -> usize {
    let original = slot_original::<GenerateFn>(kind::GENERATE);
    scoped_run::generate(original, ret.value(), a, b, c, d, e, f, g, h, i, j)
}

/// InitializeShip (thunk slot 3136).
#[allow(clippy::too_many_arguments)]
pub extern "C" fn initialize(
    a: usize,
    b: usize,
    c: usize,
    d: usize,
    e: usize,
    f: u8,
    g: usize,
    h: c_uint,
    i: u8,
    ret: Address,
) {
    let args = [
        a as u64,
        b as u64,
        c as u64,
        d as u64,
        e as u64,
        u64::from(f),
        g as u64,
        u64::from(h),
        u64::from(i),
    ];
    let original = slot_original::<InitializeFn>(kind::INITIALIZE);
    forward(kind::INITIALIZE, ret.value(), &args, true, || original(a, b, c, d, e, f, g, h, i), no_answer);
}

/// The pilot creation (thunk slot 3200).
#[allow(clippy::too_many_arguments)]
pub extern "C" fn pilot(
    a: usize,
    b: usize,
    c: usize,
    d: usize,
    e: usize,
    f: usize,
    g: usize,
    ret: Address,
) -> usize {
    let args = [a as u64, b as u64, c as u64, d as u64, e as u64, f as u64, g as u64];
    let original = slot_original::<PilotFn>(kind::PILOT);
    forward(kind::PILOT, ret.value(), &args, true, || original(a, b, c, d, e, f, g), word_answer)
}

/// The NavigationController create (thunk slot 3264; scoped_run::navigation).
pub extern "C" fn navigation(a: usize, b: usize, c: usize, d: usize, e: u8, f: u8, ret: Address) {
    let original = slot_original::<NavigationFn>(kind::NAVIGATION);
    scoped_run::navigation(original, ret.value(), a, b, c, d, e, f);
}

/// The Agent constructor (thunk slot 3328).
pub extern "C" fn agent(a: usize, b: usize, c: usize, d: usize, ret: Address) -> usize {
    let args = [a as u64, b as u64, c as u64, d as u64];
    let original = slot_original::<AgentFn>(kind::AGENT);
    forward(kind::AGENT, ret.value(), &args, false, || original(a, b, c, d), word_answer)
}

/// The movement-controller setter (thunk slot 3392).
pub extern "C" fn setter(a: usize, b: usize, c: u8, ret: Address) {
    let args = [a as u64, b as u64, u64::from(c)];
    let original = slot_original::<SetterFn>(kind::SETTER);
    forward(kind::SETTER, ret.value(), &args, false, || original(a, b, c), no_answer);
}

/// Random::FloatState (thunk slot 3456): the generator state and a bound, its bits in the record.
pub extern "C" fn random(state: *mut u64, bound: f32, ret: Address) -> f32 {
    let args = [state as usize as u64, u64::from(bound.to_bits())];
    let original = slot_original::<RandomFn>(kind::RANDOM);
    forward(kind::RANDOM, ret.value(), &args, false, || original(state, bound), float_answer)
}

/// The SendEventImmediate query in the controller create (X4's function itself; no thunk slot).
pub extern "C" fn event_query(
    owner: usize,
    event_type: c_uint,
    minimum: f64,
    maximum: f64,
    flag: u8,
    ret: Address,
) -> u8 {
    let args = [owner as u64, u64::from(event_type), minimum.to_bits(), maximum.to_bits(), u64::from(flag)];
    let original = event_original::<EventQueryFn>(event_source::function::SEND_EVENT_IMMEDIATE.rva);
    forward(
        kind::EVENT_QUERY,
        ret.value(),
        &args,
        false,
        || original(owner, event_type, minimum, maximum, flag),
        byte_answer,
    )
}

/// The PostEvent call in the controller create (X4's function itself; no thunk slot).
pub extern "C" fn post(owner: usize, event: usize, due: f64, flag: u8, ret: Address) {
    let args = [owner as u64, event as u64, due.to_bits(), u64::from(flag)];
    let original = event_original::<PostFn>(event_source::function::POST_EVENT.rva);
    forward(kind::POST, ret.value(), &args, false, || original(owner, event, due, flag), no_answer);
}
