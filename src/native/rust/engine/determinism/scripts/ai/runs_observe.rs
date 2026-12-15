//! Select AI calls on the UI thread, sampling only eligible contexts.
use x4::c::{Opaque, Reader};
use x4::data::{ai_script_context, exec_state};
use x4::guard::{self, Flow};
use x4::{Address, gate};

use super::state::STATE;
use super::types::{Frame, NAME_BYTES};
use super::{c_api, origin_track, owners_find, runs_execute, scripts_read};

/// The script reference data points inside its context. A value equal to the base gives a null context.
fn context(exec: Address) -> Option<Address> {
    if !gate::active()
        || gate::boot_phase() != 3
        || !gate::on_frame_thread()
        || !origin_track::is_script(exec)
    {
        return None;
    }
    let data = exec.offset(exec_state::CONTEXT_DATA).read::<usize>()?;
    data.checked_sub(ai_script_context::SCRIPT_REF_BASE).map(Address::new)
}

/// Record a script's identity and PCs around its scoped run. A missing name still runs the original.
fn sample(actor: u32, context: Address, exec: Opaque) {
    let index = actor as usize - 1;
    let mut name = [0u8; NAME_BYTES];
    let out = c_api::name_buffer(&mut name);
    let hash = scripts_read::name(Reader::GATE, context, out).unwrap_or(0);
    if hash == 0 {
        c_api::failure();
        return origin_track::run(exec);
    }
    let sample = &STATE.samples[index];
    if sample.tick.get() != gate::tick() {
        sample.tick.set(gate::tick());
        sample.calls.set(0);
    }
    sample.calls.bump();
    c_api::count_call();
    sample.script_hash.set(hash);
    let end = name.iter().position(|&b| b == 0).expect("terminated script name");
    sample.script.with_mut(|script| script[..=end].copy_from_slice(&name[..=end]));
    let pc = Address::new(exec.value()).offset(exec_state::PROGRAM_COUNTER);
    sample.pc_before.set(pc.load_plain());
    let rng = runs_execute::current_rng();
    if rng.is_null() {
        c_api::failure();
    }
    runs_execute::execute(Some(origin_track::run), c_api::address_of(sample), actor, rng, exec);
    STATE.samples[index].pc_after.set(pc.load_plain());
}

/// Validate the context before resolving its owner.
fn observe(exec: Opaque) {
    let Some(context) = context(Address::new(exec.value())) else {
        return origin_track::run(exec);
    };
    if let Some(actor) = owners_find::actor(context) {
        sample(actor, context, exec);
    } else {
        origin_track::run(exec);
    }
}

/// The return-address entry. Keep abort and frame pop in the finally block.
pub fn run(exec: Opaque, caller: Address) {
    let frame = Frame::empty();
    let at = c_api::address_of(&frame);
    let entered = origin_track::begin(at, exec, caller);
    guard::finally_flow(
        || {
            observe(exec);
            Flow::Done(())
        },
        |abnormal| {
            if abnormal {
                c_api::failure();
            }
            origin_track::end(at, entered);
        },
    );
}
