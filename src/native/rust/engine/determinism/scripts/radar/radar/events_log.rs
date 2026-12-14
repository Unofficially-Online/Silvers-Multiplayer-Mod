//! The hook: X4's OnGravidarHasScanned inside the radar's creation origin scope, with a fixture actor's row
//! (C's radar_handler and radar_execute).
use x4::Ordering::SeqCst;
use x4::c::{Opaque, c_char};
use x4::data::{component, script_event_handler};
use x4::guard::{self, Flow};
use x4::{Address, Cell, image, os};

use super::c_api;
use super::state::STATE;
use super::types::{ACTOR_CAPACITY, HandlerFn, LIMIT, OriginScope, PHASE_RUNNING, SCRIPT_TEXT};

/// X4's call through the swapped vtable entry from `back` (C's radar_handler): the source shown to the
/// creation registry, then X4's own handler once inside the scope.
pub extern "C" fn handler(context: Opaque, source: Opaque, flags: u32, back: Address) {
    c_api::observe_chain(source);
    let original = image::address(script_event_handler::function::ON_GRAVIDAR_HAS_SCANNED.rva)
        .as_c_fn::<HandlerFn>()
        .expect("ScriptEventHandler::OnGravidarHasScanned");
    execute(original, context, source, flags, back.value());
}

/// The origin scope around X4's handler, a fixture actor's row before it (C's radar_execute): the origin left
/// when the handler returns; a failure counted and the origin aborted when X4 unwinds through it.
pub fn execute(original: HandlerFn, context: Opaque, source: Opaque, flags: u32, caller: usize) {
    let origin = OriginScope(Cell::new([0; 296]));
    c_api::origin_enter(&origin, caller, context, source, flags);
    let actor = if c_api::stats_active() != 0 && c_api::boot_phase() == PHASE_RUNNING {
        c_api::ai_actor(context)
    } else {
        0
    };
    if actor != 0 {
        actor_log(actor, context, source, flags);
    }
    guard::finally_flow(
        || {
            original(context, source, flags);
            c_api::origin_leave(&origin, 0);
            Flow::Done(())
        },
        |abnormal| {
            if abnormal {
                STATE.failures.fetch_add(1, SeqCst);
                c_api::origin_abort(&origin);
            }
        },
    );
}

/// A fixture actor's event: another thread is a failure; on the UI thread it is counted and, outside play
/// mode, written as a row (a full table or an unreadable name loses the row, not the session).
fn actor_log(actor: u32, context: Opaque, source: Opaque, flags: u32) {
    if os::thread_id() != c_api::ui_thread() {
        STATE.failures.fetch_add(1, SeqCst);
        return;
    }
    if c_api::gate_play_mode() != 0 {
        STATE.calls.bump();
        return;
    }
    STATE.calls.bump();
    let mut script = [0 as c_char; SCRIPT_TEXT];
    let count = STATE.event_count.get();
    if count as usize == LIMIT {
        STATE.dropped.bump();
        return;
    }
    let mut source_id = 0u64;
    let named = c_api::ai_script(context, &mut script) != 0;
    if !named || (!source.is_null() && !source_id_read(source, &mut source_id)) {
        STATE.unreadable.bump();
        return;
    }
    let source_actor = actor_find(source, source_id);
    STATE.event_count.set(count + 1);
    let mut event = STATE.events.at(count as usize);
    event.tick = c_api::stats_issued();
    event.ordinal = STATE.calls.get();
    event.actor = actor;
    event.source = source_actor;
    event.flags = flags;
    script_copy(&mut event.script, &script);
    STATE.events.set_at(count as usize, event);
}

/// The source's runtime ID into `id` (C's read_local of 8 bytes at source + 8); false when unreadable.
fn source_id_read(source: Opaque, id: &mut u64) -> bool {
    match Address::new(source.value()).offset(component::RUNTIME_ID.offset).read::<u64>() {
        Some(value) => {
            *id = value;
            true
        }
        None => false,
    }
}

/// The fixture actor (1-based) that is `source` with runtime ID `id`, the last such slot; 0 when none.
fn actor_find(source: Opaque, id: u64) -> u32 {
    let mut found = 0;
    for slot in 0..ACTOR_CAPACITY {
        if source.value() == c_api::actor_component(slot).value()
            && id == c_api::actor_id(slot)
            && !source.is_null()
        {
            found = slot + 1;
        }
    }
    found
}

/// C's strcpy of the script name: its bytes up to and with the first 0; the row's bytes after it stay.
fn script_copy(to: &mut [c_char; SCRIPT_TEXT], from: &[c_char; SCRIPT_TEXT]) {
    for (place, &byte) in to.iter_mut().zip(from.iter()) {
        *place = byte;
        if byte == 0 {
            break;
        }
    }
}
