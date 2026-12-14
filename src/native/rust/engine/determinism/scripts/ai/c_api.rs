//! The C tests supply their own samples and origin records. Both languages share the C words, flags,
//! counters and thread-local heads. Only the two-word swap still needs the C unsigned 128-bit ABI.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::Address;
use x4::c::{Opaque, Reader, flag, refer};
use x4::data::{ai_director, exec_state};

use super::types::{ACTORS, Dispatch, Frame, NAME_BYTES, OriginScope, Sample};
use super::{entry_install, lua_export, origin_track, owners_find, runs_execute, runs_observe, scripts_read};

/// Address of a live stack record or a fixture's sample.
pub fn address_of<T>(record: &T) -> Address {
    Address::new(core::ptr::from_ref(record) as usize)
}

/// The local name buffer for the gate's reader.
pub fn name_buffer(buffer: &mut [u8; NAME_BYTES]) -> Address {
    Address::new(buffer.as_mut_ptr() as usize)
}

/// Read to the original output address. Leave partial bytes in place on a failed callback.
pub fn copy_name(reader: Reader, data: Address, out: Address, size: usize) -> bool {
    let read = reader.0.expect("ai_script_with reader");
    read(data.as_c().cast(), out.as_c().cast(), size) != 0
}

/// A sample's fields may change during the interpreter call. Obtain a fresh view on each side.
pub fn sample<'a>(at: Address) -> &'a Sample {
    refer(at.as_c().cast::<Sample>()).expect("ai_execute sample")
}

/// A frame from the current thread, including a frame supplied by a C caller.
pub fn frame<'a>(at: Address) -> &'a Frame {
    refer(at.as_c().cast::<Frame>()).expect("AI origin frame")
}

/// The active dispatch of the current thread.
pub fn dispatch<'a>(at: Address) -> &'a Dispatch {
    refer(at.as_c().cast::<Dispatch>()).expect("AI origin dispatch")
}

/// The first guarded identity read targets the caller's record directly.
pub fn read_value(source: Address, frame: &Frame) -> bool {
    read_word(source, Address::new(frame.value.as_ptr() as usize)) != 0
}

/// Preserve the result of the second identity read even when the ID is zero.
pub fn read_id(source: Address, frame: &Frame) -> bool {
    read_word(source, Address::new(frame.id.as_ptr() as usize)) != 0
}

/// One registry scope receives the exact TLS and RNG pointers observed at entry.
pub fn origin_enter(
    scope: Address,
    caller: usize,
    exec: Opaque,
    context: Address,
    tls: Opaque,
    rng: Address,
) {
    origin_enter_c(scope, caller, exec, context, tls, rng);
}

/// Both script entry points zero the returned hash on a refused name.
fn script(reader: Reader, context: Opaque, out: *mut c_char) -> u64 {
    scripts_read::name(reader, Address::new(context.value()), Address::new(out as usize)).unwrap_or(0)
}

x4::c_api! {
    module "determinism/scripts/ai" prefix x4ai;
    functions {
        fn ai_origin_begin(frame: *mut Frame, exec: Opaque, caller: usize) -> c_int =
            flag(origin_track::begin(Address::new(frame as usize), exec, Address::new(caller)));
        fn ai_origin_end(frame: *mut Frame, entered: c_int) =
            origin_track::end(Address::new(frame as usize), entered != 0);
        fn ai_origin_consume(exec: Opaque) -> u64 = origin_track::consume(exec);
        fn ai_call_original(original: Option<extern "C" fn(Opaque)>, exec: Opaque) =
            origin_track::call(original, exec);
        fn ai_dispatch_original(exec: Opaque) = origin_track::run(exec);
        fn ai_actor(context: Opaque) -> c_uint =
            owners_find::actor(Address::new(context.value())).unwrap_or(0);
        fn ai_script_with(read: Option<extern "C" fn(*const c_void, *mut c_void, usize) -> c_int>,
                          context: Opaque, text: *mut c_char) -> u64 = script(Reader(read), context, text);
        fn ai_script(context: Opaque, text: *mut c_char) -> u64 = script(Reader::GATE, context, text);
        fn ai_execute(original: Option<extern "C" fn(Opaque)>, sample: *mut Sample, actor: c_uint,
                      rng: *mut u64, exec: Opaque) =
            runs_execute::execute(original, Address::new(sample as usize), actor,
                Address::new(rng as usize), exec);
        fn ai_current_rng() -> *mut u64 = runs_execute::current_rng().as_c().cast::<u64>();
        #[return_address] fn ai_run(exec: Opaque, ret: Address) = runs_observe::run(exec, ret);
        fn ai_install(seed: c_int) -> c_int = flag(entry_install::install(seed));
        fn ai_restore() = entry_install::restore();
    }
    lua {
        lua_ai = lua_export::ai;
    }
    imports {
        fn boot_options() -> u64 = "boot_options";
        fn installed() -> c_int = "ai_installed";
        fn restored() -> c_int = "ai_restored";
        fn seeded() -> c_int = "ai_seeded";
        fn set_installed(value: c_int) = "ai_installed = value";
        fn set_restored(value: c_int) = "ai_restored = value";
        fn set_seeded(value: c_int) = "ai_seeded = value";
        fn mark_verified() = "ai_full_layout_verified = 1";
        fn count_call() = "++ai_calls";
        fn failure() = "++ai_failures";
        fn failure_interlocked() = "InterlockedIncrement64((volatile LONG64 *)&ai_failures)";
        fn original_word() -> Address = "(unsigned char *)&ai_original_word";
        fn patched_word() -> Address = "(unsigned char *)&ai_patched_word";
        fn swap_in() -> c_int = "ai_swap(ai_original_word, ai_patched_word)";
        fn swap_back() -> c_int = "ai_swap(ai_patched_word, ai_original_word)";
        fn current_frame() -> Address = "(unsigned char *)ai_origin_current";
        fn set_frame(at: Address) = "ai_origin_current = (ai_origin_frame *)(void *)at";
        fn current_dispatch() -> Address = "(unsigned char *)ai_origin_dispatch_current";
        fn set_dispatch(at: Address) = "ai_origin_dispatch_current = (ai_origin_dispatch *)(void *)at";
        fn read_word(source: Address, dest: Address) -> c_int = "read_local(source, dest, 8)";
        fn actor_component(index: c_uint) -> Address = "actor_components[index]";
        fn actor_id(index: c_uint) -> u64 = "actor_ids[index]";
        fn ship_number(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn actor_seed(domain: u64, tick: u64, actor: c_uint, stream: u64, ordinal: u64, detail: u64) -> u64 =
            "actor_seed(domain, tick, actor, stream, ordinal, detail)";
        fn observe_chain(entity: Address) = "registry_observe_chain(entity, REGISTRY_AI)";
        fn observe_ai(exec: Opaque, context: Address, caller: Address) =
            "registry_observe_ai(exec, context, caller)";
        fn origin_tls() -> Opaque = "registry_origin_tls()";
        fn origin_rng(tls: Opaque) -> Address = "(unsigned char *)registry_origin_rng(tls)";
        fn origin_enter_c(scope: Address, caller: usize, exec: Opaque, context: Address,
                          tls: Opaque, rng: Address) =
            "registry_origin_enter((registry_origin_scope *)(void *)scope, REGISTRY_ORIGIN_AI, caller, exec, context, NULL, 0, 0, 0, tls, (uint64_t *)(void *)rng)";
        fn origin_leave(scope: Address) =
            "registry_origin_leave((registry_origin_scope *)(void *)scope, 0)";
        fn origin_abort(scope: Address) = "registry_origin_abort((registry_origin_scope *)(void *)scope)";
    }
    constants {
        ACTOR_CAPACITY = ACTORS;
        AI_WORD = ai_director::site::MOVE_EXEC_STATE_RUN_CALL_WORD.rva;
        AI_ORIGINAL = exec_state::function::RUN.rva;
    }
    layouts {
        type ai_sample = Sample {
            tick: tick, calls: calls, script_hash: script_hash, pc_before: pc_before, pc_after: pc_after,
            rng_before: rng_before, rng_after: rng_after, script: script
        };
        type ai_origin_frame = Frame {
            previous: previous, exec: exec, value: value, id: id, valid: valid
        };
        type ai_origin_dispatch = Dispatch { previous: previous, owner: owner, consumed: consumed };
        type registry_origin_scope = OriginScope {};
    }
    c_includes {
        "determinism/scripts/ai/c_kept_swap.h";
    }
}
