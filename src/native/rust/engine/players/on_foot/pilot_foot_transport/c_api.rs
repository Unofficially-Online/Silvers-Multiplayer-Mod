//! What the C unit sees of foot transport while C code still reads it (tools/dev/rust_shell.py), its calls into X4
//! through the state's function pointers (C tests may set their own), and its C neighbours: pilot_native's image
//! base and clock, pilot_slots' slots, scope and near page, pilot_present's site install, the script hooks' slot
//! swap, pilot_foot_slots' walking controllers, pilot_foot_body's installed flags, counters and room notice.
use core::ptr;

use x4::c::*;
use x4::data::{
    component, container, perform_transporter_transition_event, transport_player_to_target_action,
};
use x4::facts::Function;
use x4::{Address, CText, image};

use super::state::STATE;
use super::types::{
    CARRY_STUB, CarryFn, DOOR_TICKS, DispatchFn, Door, LAST_SLOT, MATRIX_FLOATS, Matrix, WAIT_TICKS, WAITS,
    Wait,
};
use super::{event_dispatch, lua_export, place_compute, slot_carry, transport_install, travel_note};

/// The dispatch's entry in the event's vtable, slot 2 (the slot fact holds the entry's RVA over 8, not the index).
const DISPATCH_SLOT: u32 = 2;
/// The bytes of a vtable entry.
const ENTRY_BYTES: u32 = 8;

/// C's hash_ok(X4P(rva), size, sha) on a pinned function.
pub fn pin_holds(pin: &Function) -> bool {
    x4::mem::hash_ok_at(image::p(pin.rva), pin.size, pin.sha())
}

/// X4's three functions are set (`pftr_connection && pftr_relative && pftr_room_handler`).
pub fn functions_set() -> bool {
    STATE.connection.get().is_some() && STATE.relative.get().is_some() && STATE.room_handler.get().is_some()
}

/// X4's GetTransformRelativeTo is set (pftr_relative != NULL).
pub fn relative_set() -> c_int {
    flag(STATE.relative.get().is_some())
}

/// X4's transform of `component` at `connection` into `m` (pftr_connection(c, m, connection, time, 1, 1, NULL);
/// called unchecked as C).
pub fn connection(component_at: Address, m: &mut Matrix, connection_at: Address, time: f64) {
    STATE.connection.get().expect("pftr_connection")(
        component_at.as_c().cast(),
        m.m.as_mut_ptr(),
        connection_at.as_c().cast(),
        time,
        1,
        1,
        ptr::null_mut(),
    );
}

/// X4's transform of `component_at` relative to `space` at `time` into `m` (pftr_relative, flag 0; called
/// unchecked as C).
pub fn relative_to(component_at: Address, m: &mut Matrix, time: f64, space: Address) {
    STATE.relative.get().expect("pftr_relative")(
        component_at.as_c().cast(),
        m.m.as_mut_ptr(),
        time,
        space.as_c().cast(),
        0,
    );
}

/// X4's own room change of `player` into `room` at `place` (pftr_room_handler(player, player, time, room, place,
/// 1, 1); called unchecked as C).
pub fn room_handler(player: Address, time: f64, room: Address, place: &mut Matrix) {
    STATE.room_handler.get().expect("pftr_room_handler")(
        player.as_c().cast(),
        player.as_c().cast(),
        time,
        room.as_c().cast(),
        place.m.as_mut_ptr().cast(),
        1,
        1,
    );
}

/// The event's dispatch wrapper: X4's own dispatch inside (pftr_dispatch).
fn dispatch_hook(event: *mut void, listener: *mut void, target: *mut void, time: f64) {
    event_dispatch::dispatch(Address::new(event as usize), || {
        perform_transporter_transition_event::function::DISPATCH.as_c_fn::<DispatchFn>()(
            event, listener, target, time,
        );
    });
}

/// The carry call's wrapper: X4's own carry for anything that is not a slot's (pftr_carry).
#[allow(clippy::too_many_arguments)]
fn carry_hook(
    container_at: *mut void,
    out: *mut void,
    from: *mut void,
    from_connection: *mut void,
    to: *mut void,
    to_connection: *mut void,
    entity: *mut void,
    time: f64,
) {
    let ends = [from, from_connection, to, to_connection].map(|p| Address::new(p as usize));
    event_dispatch::carry(ends, Address::new(entity as usize), time, || {
        container::proposed::function::CARRY_TRANSPORTER_ENTITIES.as_c_fn::<CarryFn>()(
            container_at,
            out,
            from,
            from_connection,
            to,
            to_connection,
            entity,
            time,
        );
    });
}

/// pftr_place on C's arrays (tests): the inputs read first, the result written last.
fn place_at(entity: *const f32, from: *const f32, to: *const f32, out: *mut f32) {
    let read = |p: *const f32| refer(p.cast::<[f32; MATRIX_FLOATS]>()).expect("pftr_place input");
    let placed = place_compute::place(read(entity), read(from), read(to));
    slice_mut(out, MATRIX_FLOATS).copy_from_slice(&placed);
}

/// pftr_note for C: the noted record (the press writes its locked doors into it), NULL when nothing is noted.
fn note_at(slot: c_uint, to: u64) -> *mut Wait {
    travel_note::note(slot, to).map_or(ptr::null_mut(), |wait| ptr::from_ref(wait).cast_mut())
}

/// pftr_door_held for C: a locked booth's trigger sees nobody nearby until its carry.
fn door_held_at(component: *const void, trigger: *const void) -> c_int {
    flag(travel_note::door_held(Address::new(component as usize), Address::new(trigger as usize)))
}

/// pftr_identity on C's array: the identity PosRot.
fn identity_at(m: *mut f32) {
    slice_mut(m, MATRIX_FLOATS).copy_from_slice(&Matrix::identity().m);
}

x4::c_api! {
    module "players/on_foot/pilot_foot_transport" prefix x4pftr;
    state {
        pftr_connection: Option<extern "C" fn(*mut void, *mut f32, *mut void, f64, u8, u8, *mut void)> = STATE.connection;
        pftr_relative: Option<extern "C" fn(*mut void, *mut f32, f64, *mut void, u8)> = STATE.relative;
        pftr_room_handler: Option<extern "C" fn(*mut void, *mut void, f64, *mut void, *mut void, u8, u8)> = STATE.room_handler;
        pftr_site_patched: [u8; 5] = STATE.site_patched;
        pftr_waits: [Wait; 8] = STATE.waits;
        pftr_current: c_uint = STATE.current;
    }
    functions {
        #[hook] fn pftr_dispatch(event: *mut void, listener: *mut void, target: *mut void, time: f64) =
            dispatch_hook(event, listener, target, time);
        #[hook] fn pftr_carry(container_at: *mut void, out: *mut void, from: *mut void, from_connection: *mut void,
            to: *mut void, to_connection: *mut void, entity: *mut void, time: f64) =
            carry_hook(container_at, out, from, from_connection, to, to_connection, entity, time);
        fn pftr_note(slot: c_uint, to: u64) -> *mut Wait = note_at(slot, to);
        fn pftr_door_held(component: *const void, trigger: *const void) -> c_int = door_held_at(component, trigger);
        fn pftr_take(to: u64) -> c_uint = travel_note::take(to);
        fn pftr_place(entity: *const f32, from: *const f32, to: *const f32, out: *mut f32) =
            place_at(entity, from, to, out);
        fn pftr_identity(m: *mut f32) = identity_at(m);
        fn pftr_end_effects(player: *mut void, from: *mut void, source: *mut void, to: *mut void, target: *mut void) =
            slot_carry::end_effects(Address::new(player as usize), [from, source, to, target].map(|v| Address::new(v as usize)));
        fn pftr_rest_after(from: Address, source: Address, to: Address, target: Address) =
            event_dispatch::rest_after([from, source, to, target]);
        fn pftr_install(on: c_int) = transport_install::install(on != 0);
    }
    lua {
        lua_pilot_foot_place = lua_export::pilot_foot_place;
    }
    imports {
        fn bind_effects() -> c_int = "pftr_effects_bind()";
        fn effects_set() -> c_int = "pftr_deactivate && pftr_unlock";
        fn deactivate(player: Address, pad: Address, link: Address) = "pftr_deactivate(player, pad, link)";
        fn unlock(player: Address, pad: Address, link: Address) = "pftr_unlock(player, pad, link)";
        fn rest(player: Address, pad: Address, link: Address) = "(void)uics_transporter_rest(player, pad, link)";
        fn rest_all(from: Address, source: Address, to: Address, target: Address) -> c_uint =
            "uics_transporter_rest_all(from, source, to, target)";
        fn count_rest(n: c_uint) =
            "(void)(InterlockedIncrement64(&pftr_rest_carries), InterlockedAdd64(&pftr_rested, (LONG64)n), InterlockedExchange64(&pftr_rest_last, (LONG64)n))";
        fn rest_clear() = "(void)(pftr_rest_carries = pftr_rested = pftr_rest_last = 0)";
        fn pnat_base() -> Address = "pnat_base";
        fn slots_page() -> Address = "pslot_page";
        fn slots_page_alloc() -> Address = "(pslot_page = pslot_alloc_page())";
        fn installed() -> c_int = "pftr_installed";
        fn set_installed(on: c_int) = "(void)(pftr_installed = on)";
        fn room_installed() -> c_int = "pfbody_room_installed";
        fn count_notes() = "(void)InterlockedIncrement64(&pftr_notes)";
        fn count_carried() = "(void)InterlockedIncrement64(&pftr_carried)";
        fn count_skipped() = "(void)InterlockedIncrement64(&pftr_skipped)";
        fn count_idle() = "(void)InterlockedIncrement64(&pftr_idle)";
        fn snap_carry(k: c_uint, from: Address, source: Address, to: Address, target: Address) =
            "pftr_snap(PFTR_SNAP_CARRY, k, from, source, to, target)";
        fn snap_carried(k: c_uint, from: Address, source: Address, to: Address, target: Address) =
            "pftr_snap(PFTR_SNAP_CARRIED, k, from, source, to, target)";
        fn counters_clear() = "(void)(pftr_notes = pftr_carried = pftr_skipped = pftr_idle = 0)";
        // the booth doors held closed during a carry (pilot_foot_body's c_shared.h; X4LS_BOOTH_DOORS)
        fn doors_on() -> c_int = "pftr_doors_on";
        fn door_until() -> u64 = "pftr_door_until";
        // a second player's departure door that only it has: its uncounted close finished at the carry
        // (ui_compslot/c_kept_booth.h)
        fn departure_rest(player: Address, component: Address, connection: Address) =
            "uics_departure_rest(player, component, connection)";
        fn doors_arm(on: c_int) =
            "(void)(pftr_doors_on = on, pftr_door_until = 0, pftr_door_hits = pftr_door_closing = 0)";
        fn site_install() -> c_int =
            "pres_site_install(PFTR_CARRY_SITE, PFTR_CARRY, PFTR_CARRY_STUB, (void *)pftr_carry, pftr_site_patched)";
        fn site_uninstall() -> c_int = "pres_site_uninstall(PFTR_CARRY_SITE, PFTR_CARRY, pftr_site_patched)";
        fn dispatch_slot_take() -> c_int =
            "script_rng_slot_swap(PFTR_EVENT_DISPATCH_SLOT, X4P(PFTR_EVENT_DISPATCH), (void *)pftr_dispatch)";
        fn dispatch_slot_give() -> c_int =
            "script_rng_slot_swap(PFTR_EVENT_DISPATCH_SLOT, (void *)pftr_dispatch, X4P(PFTR_EVENT_DISPATCH))";
        fn issued() -> u64 = "stats.issued";
        fn walking_fpc(k: c_uint) -> Address = "pfslot_walking_fpc(k)";
        fn slot_walking(k: c_uint) -> c_int = "pslots[k].walking";
        fn slot_player(k: c_uint) -> Address = "pslots[k].player";
        fn slot_room(k: c_uint) -> Address = "pslots[k].room";
        fn set_slot_walk_room(k: c_uint, room: Address) = "(void)(pslots[k].walk_room = room)";
        fn slot_at(k: c_uint) -> Address = "pslot_at(&pslots[k])";
        fn slot_ship_dying(k: c_uint) -> c_int = "pslot_ship_dying(&pslots[k])";
        fn slot_dead(k: c_uint) -> c_uint = "pilot_slots[k - 1].dead";
        fn body_mask() -> c_uint = "pfbody_mask";
        fn scope_slot() -> c_uint = "pstk_scope_slot";
        fn slot_enter(k: c_uint) -> c_int = "pslot_enter(k)";
        fn slot_leave(k: c_uint) -> c_int = "pslot_leave(k)";
        fn slot_async(why: CText) = "pslot_async(why)";
        fn room_notice(k: c_uint, old: Address, room: Address) = "pfbody_room_notice(k, old, room)";
        fn time_set() -> c_int = "pnat_fn.time != NULL";
        fn time_now(now: &mut f64) -> c_int = "pnat_fn.time(now)";
        fn accept_ui() -> c_int = "accept_ui()";
        fn p1_walker() -> Address = "(pfoot_armed && pfoot_state == PFOOT_WALKING ? pslot_p1 : NULL)";
        fn slot_walker(k: c_uint) -> Address = "(pfslot_walking_fpc(k) ? pslots[k].player : NULL)";
        fn component_of(id: u64) -> Address = "uirep_component(id)";
    }
    constants {
        PILOT_SLOTS = LAST_SLOT;
        PFTR_EVENT_DISPATCH_SLOT = perform_transporter_transition_event::global::VTABLE.rva + DISPATCH_SLOT * ENTRY_BYTES;
        PFTR_EVENT_DISPATCH = perform_transporter_transition_event::function::DISPATCH.rva;
        PFTR_EVENT_DISPATCH_SIZE = perform_transporter_transition_event::function::DISPATCH.size;
        PFTR_EVENT_TARGET = perform_transporter_transition_event::TARGET_ID;
        PFTR_HANDLER = container::proposed::function::HANDLE_TRANSPORTER_TRANSITION.rva;
        PFTR_HANDLER_SIZE = container::proposed::function::HANDLE_TRANSPORTER_TRANSITION.size;
        PFTR_CARRY_SITE = container::proposed::site::TRANSPORTER_CARRY_CALL.rva;
        PFTR_CARRY = container::proposed::function::CARRY_TRANSPORTER_ENTITIES.rva;
        PFTR_CARRY_STUB = CARRY_STUB;
        PFTR_EXECUTE = transport_player_to_target_action::proposed::function::EXECUTE.rva;
        PFTR_EXECUTE_SIZE = transport_player_to_target_action::proposed::function::EXECUTE.size;
        PFTR_CONNECTION = component::proposed::function::CONNECTION_TRANSFORM.rva;
        PFTR_CONNECTION_SIZE = component::proposed::function::CONNECTION_TRANSFORM.size;
        PFTR_RELATIVE = component::proposed::pin::TRANSFORM_RELATIVE_TO_WHOLE.rva;
        PFTR_RELATIVE_SIZE = component::proposed::pin::TRANSFORM_RELATIVE_TO_WHOLE.size;
        PFTR_WAITS = WAITS;
        PFTR_WAIT_TICKS = WAIT_TICKS;
        PFTR_DOOR_TICKS = DOOR_TICKS;
    }
    layouts {
        type pftr_door = Door { component: component, connection: connection };
        type pftr_wait = Wait { slot: slot, to: to, tick: tick, doors: doors };
    }
}
