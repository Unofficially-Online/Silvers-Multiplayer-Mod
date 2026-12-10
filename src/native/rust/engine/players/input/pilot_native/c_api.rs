//! What the C unit sees of pilot native's part 1 (install, the pass schedule, the restore chain, the status row),
//! and what it reads of the C: the module state, the entry patches' table and the routers (kept C, c_shared.h and
//! c_kept.h), the compare-and-swap writers and the callback vector walk (c_kept_sites.h), and the slot modules the
//! pass schedule and the restore chain call.
use x4::c::*;
use x4::{Address, CText};

use super::state::STATE;
use super::types::*;

use super::{
    changed_write, lua_export, modules_restore, pass_apply, pieces_install, pieces_verify, status_write,
};

/// C's pilot_refresh_fn: X4's input context refresh (flight control on or off).
pub type RefreshFn = extern "C" fn(c_char);
/// C's pilot_authority_fn: X4's pathing authority predicate for a controller.
pub type AuthorityFn = extern "C" fn(*mut void) -> u8;

/// What pilot_inputs hands the pass for X4's controls: the refresh, the deactivation counter, the requested
/// contexts byte, the flight-control byte and the authority predicate, as C's pointers.
#[derive(Clone, Copy)]
pub struct Controls {
    /// X4's input context refresh.
    refresh: Option<RefreshFn>,
    /// X4's control deactivation count.
    counter: *mut u32,
    /// X4's "input contexts requested" byte.
    contexts: *const u8,
    /// X4's flight-control byte.
    flight: *const u8,
    /// X4's authority predicate.
    authority: Option<AuthorityFn>,
}

impl Controls {
    /// pilot_controls_take(refresh, counter, contexts, present): controls parked by our share; true taken.
    pub fn take(&self, present: bool) -> bool {
        is(controls_take(self.refresh, self.counter, self.contexts, flag(present)))
    }

    /// pilot_controls_check(..., controller, present): the parked controls still hold; true held.
    pub fn check(&self, controller: Address, present: bool) -> bool {
        let controller = controller.as_c();
        is(controls_check(
            self.refresh,
            self.counter,
            self.contexts,
            self.flight,
            self.authority,
            controller,
            flag(present),
        ))
    }

    /// pilot_controls_release(refresh, counter, present): controls back to X4.
    pub fn release(&self, present: bool) {
        controls_release(self.refresh, self.counter, flag(present));
    }

    /// C's `counter && contexts && read_local(counter, 4) && read_local(contexts, 1) && (count || !requested)`.
    pub fn held_by_ui(&self) -> bool {
        if self.counter.is_null() || self.contexts.is_null() {
            return false;
        }
        let count = Address::new(self.counter as usize).read::<u32>();
        let requested = count.and_then(|_| Address::new(self.contexts as usize).read::<u8>());
        matches!((count, requested), (Some(count), Some(requested)) if count != 0 || requested == 0)
    }
}

/// An address C hands over, as ours.
fn at<T>(pointer: *const T) -> Address {
    Address::new(pointer as usize)
}

/// pnat_vector_entry as an address (C's `void **`).
pub fn vector_entry() -> Address {
    at(vector_entry_c())
}

/// pnat_vector_entry = entry (the SPACE entry found, or none).
pub fn set_vector_entry(entry: Address) {
    set_vector_entry_c(entry.as_c().cast());
}

/// pnat_vector_find(input, X4's SPACE callback, &pnat_vector_entry): how often it stands in the vector; the entry
/// written where C writes it.
pub fn find_x4_space_entry(input: Address) -> u32 {
    find_x4_space_entry_c(input)
}

/// pnat_vector_find(input, pnat_space, &where): how often our callback stands in the vector, and where its last.
pub fn find_own_space(input: Address) -> (u32, Address) {
    let mut found: *mut *mut void = core::ptr::null_mut();
    let count = find_own_space_c(input, &mut found);
    (count, at(found))
}

/// pnat_swap8(at, pnat_space, X4's SPACE callback, 0): X4's callback back in the vector entry; true swapped.
pub fn swap_space_out(entry: Address) -> bool {
    is(swap_space_out_c(entry.as_c().cast()))
}

/// pnat_swap8(at, X4's SPACE callback, pnat_space, 0): our callback in the vector entry; true swapped.
pub fn swap_space_in(entry: Address) -> bool {
    is(swap_space_in_c(entry.as_c().cast()))
}

/// The stage text C names (`pnat_stage = s`).
pub fn set_stage(stage: CText) {
    set_stage_c(stage);
}

/// pilot_stage = stage (the pilot's own stop stage).
pub fn set_pilot_stage(stage: CText) {
    set_pilot_stage_c(stage);
}

/// pearly_stage(tick, &why): false with why set when the early replay refuses.
pub fn early_stage(tick: u64, why: &mut CText) -> bool {
    is(early_stage_c(tick, why))
}

/// pstk_frame(tick, &why): false with why set when slot 1's replay refuses.
pub fn stock_frame(tick: u64, why: &mut CText) -> bool {
    is(stock_frame_c(tick, why))
}

/// uirep_frame(tick, &why): false with why set when the UI replay refuses.
pub fn replay_frame(tick: u64, why: &mut CText) -> bool {
    is(replay_frame_c(tick, why))
}

/// pnat_fn.time(&now): this thread's game time; None when the thread has none.
pub fn thread_time() -> Option<f64> {
    let mut now = 0.0f64;
    is(thread_time_c(&mut now)).then_some(now)
}

/// pnat_status(out, capacity): the row (one snprintf's count), then pilot_stock's part at `out + n` in stock mode;
/// the length, 0 when it does not fit.
fn status_c(out: *mut c_char, capacity: usize) -> c_int {
    let mut row = x4::Row::begin_c(out, capacity);
    status_write::status(&mut row);
    status_write::finish(row.length(), capacity, |n| stock_status(out.wrapping_add(n), capacity - n))
}

/// pnat_refusals_text(out, sizeof out): the refusal log drained into `out`; its length.
pub fn refusals_text(out: &mut [u8]) -> i32 {
    refusals_text_c(out.as_mut_ptr().cast(), out.len())
}

/// The controls of a pass, from C's arguments.
fn controls(
    refresh: Option<RefreshFn>,
    counter: *mut u32,
    contexts: *const u8,
    flight: *const u8,
    authority: Option<AuthorityFn>,
) -> Controls {
    Controls { refresh, counter, contexts, flight, authority }
}

x4::c_api! {
    module "players/input/pilot_native" prefix x4pnat;
    state {
        pnat_changed: [c_char; 96] = STATE.changed;
    }
    functions {
        fn pnat_install_on(controller: *mut u8, post_ship: *mut u8) -> c_int =
            flag(pieces_install::install_on(at(controller), at(post_ship)));
        fn pnat_install(controller: *mut u8) -> c_int = flag(pieces_install::install_on(at(controller), Address::NULL));
        fn pnat_uninstall() = pieces_install::uninstall();
        fn pnat_intact() -> c_int = flag(pieces_verify::intact());
        fn pnat_check(controller: *mut u8, counter: *const u32, contexts: *const u8) -> c_int =
            flag(pieces_verify::check(at(controller), controls(None, counter.cast_mut(), contexts,
                core::ptr::null(), None)));
        fn pnat_ui_hold() -> c_int = flag(pieces_verify::ui_hold());
        fn pnat_pass(tick: u64, controller: *mut u8, refresh: Option<extern "C" fn(c_char)>, counter: *mut u32,
            contexts: *const u8, flight: *const u8, authority: Option<extern "C" fn(*mut void) -> u8>) -> c_int =
            flag(pass_apply::pass(tick, at(controller), controls(refresh, counter, contexts, flight, authority)));
        fn pnat_restore() = modules_restore::restore();
        fn pnat_status(out: *mut c_char, capacity: usize) -> c_int = status_c(out, capacity);
        fn pnat_fail_changed(controller: *const u8, dead: c_int, foot: c_int) -> c_int =
            flag(changed_write::fail_changed(at(controller), dead, foot));
    }
    lua {
        lua_pilot_native = lua_export::pilot_native;
        lua_pilot_native_refusals = lua_export::pilot_native_refusals;
    }
    imports {
        fn arm(requests: c_int) -> c_int = "pnat_arm(requests)";
        fn accept_ui() -> c_int = "accept_ui()";
        fn refusals_text_c(out: *mut c_char, capacity: usize) -> c_int = "pnat_refusals_text(out, capacity)";
        fn base() -> Address = "pnat_base";
        fn image_base() -> Address = "image";
        fn mode() -> c_uint = "pnat_mode";
        fn installed() -> c_int = "pnat_installed";
        fn set_installed(v: c_int) = "(void)(pnat_installed = v)";
        fn restored() -> c_int = "pnat_restored";
        fn set_restored(v: c_int) = "(void)(pnat_restored = v)";
        fn armed() -> c_int = "pnat_armed";
        fn set_failed() = "(void)(pnat_failed = 1)";
        fn failed() -> c_int = "pnat_failed";
        fn stage() -> CText = "pnat_stage";
        fn set_stage_c(s: CText) = "(void)(pnat_stage = s)";
        fn set_pilot_stage_c(s: CText) = "(void)(pilot_stage = s)";
        fn fail_stage() -> CText = "pnat_fail_stage";
        fn controller() -> Address = "pnat_controller";
        fn set_controller(c: Address) = "(void)(pnat_controller = c)";
        fn ship() -> Address = "pnat_ship";
        fn set_ship(s: Address) = "(void)(pnat_ship = s)";
        fn input() -> Address = "pnat_input";
        fn set_input(i: Address) = "(void)(pnat_input = i)";
        fn vector_entry_c() -> *mut *mut void = "pnat_vector_entry";
        fn set_vector_entry_c(e: *mut *mut void) = "(void)(pnat_vector_entry = e)";
        fn find_x4_space_entry_c(input: Address) -> c_uint =
            "pnat_vector_find(input, X4B(pnat_base, PNAT_SPACE_RVA), &pnat_vector_entry)";
        fn count_own_space(input: Address) -> c_uint = "pnat_vector_find(input, (void *)pnat_space, NULL)";
        fn count_x4_space(input: Address) -> c_uint = "pnat_vector_find(input, X4B(pnat_base, PNAT_SPACE_RVA), NULL)";
        fn find_own_space_c(input: Address, found: *mut *mut *mut void) -> c_uint =
            "pnat_vector_find(input, (void *)pnat_space, found)";
        fn swap_space_out_c(entry: *mut *mut void) -> c_int =
            "pnat_swap8(entry, (void *)pnat_space, X4B(pnat_base, PNAT_SPACE_RVA), 0)";
        fn swap_space_in_c(entry: *mut *mut void) -> c_int =
            "pnat_swap8(entry, X4B(pnat_base, PNAT_SPACE_RVA), (void *)pnat_space, 0)";
        fn set_route_controller(c: Address) = "(void)(pnat_route_controller = c)";
        fn set_cursor_resume() = "(void)(pnat_cursor_resume = X4B(pnat_base, PNAT_CURSOR_RESUME))";
        fn routers_used() -> c_int = "pnat_routers_used()";
        fn aim_router(i: c_uint) =
            "(void)(pnat_vf_orig[i] = X4B(pnat_base, pnat_vf_originals[i]), pnat_vf_base[i] = X4B(pnat_base, pnat_vf_bases[i]))";
        fn swap_router_in(i: c_uint) -> c_int =
            "pnat_swap8((void **)(X4B(pnat_base, PNAT_VTABLE) + 8 * pnat_vf_slots[i]), pnat_vf_orig[i], (void *)(i == 0 ? pnat_vf6 : i == 1 ? pnat_vf7 : pnat_vf10), 1)";
        fn swap_router_out(i: c_uint) -> c_int =
            "pnat_swap8((void **)(X4B(pnat_base, PNAT_VTABLE) + 8 * pnat_vf_slots[i]), (void *)(i == 0 ? pnat_vf6 : i == 1 ? pnat_vf7 : pnat_vf10), pnat_vf_orig[i], 1)";
        fn router_moved(i: c_uint) -> c_int =
            "*(void *volatile *)(X4B(pnat_base, PNAT_VTABLE) + 8 * pnat_vf_slots[i]) != (void *)(i == 0 ? pnat_vf6 : i == 1 ? pnat_vf7 : pnat_vf10)";
        fn router_installed(i: c_uint) -> c_int = "pnat_vf_installed[i]";
        fn set_router_installed(i: c_uint, v: c_int) = "(void)(pnat_vf_installed[i] = v)";
        fn patch_used(i: c_uint) -> c_int = "pnat_patch_used(i)";
        fn patch_installed(i: c_uint) -> c_int = "pnat_patches[i].installed";
        fn set_patch_installed(i: c_uint, v: c_int) = "(void)(pnat_patches[i].installed = v)";
        fn patch_take_original(i: c_uint) = "memcpy(&pnat_patches[i].original, X4B(pnat_base, pnat_patches[i].rva), 16)";
        fn patch_not_expected(i: c_uint) -> c_int =
            "memcmp(&pnat_patches[i].original, X4EXPECT(pnat_patches[i].rva, pnat_patches[i].expected, 16), 16) != 0";
        fn patch_aim(i: c_uint) = "(void)(pnat_patches[i].patched = pnat_jump(pnat_patches[i].target))";
        fn patch_swap_in(i: c_uint) -> c_int =
            "pnat_swap16(pnat_patches[i].rva, pnat_patches[i].original, pnat_patches[i].patched)";
        fn patch_swap_out(i: c_uint) -> c_int =
            "pnat_swap16(pnat_patches[i].rva, pnat_patches[i].patched, pnat_patches[i].original)";
        fn patch_moved(i: c_uint) -> c_int =
            "memcmp(X4B(pnat_base, pnat_patches[i].rva), &pnat_patches[i].patched, 16) != 0";
        fn pins() -> c_int = "pnat_pins()";
        fn clear_inputs() =
            "(void)(memset(pnat_range_active, 0, sizeof(pnat_range_active)), memset(pnat_fire_held, 0, sizeof(pnat_fire_held)))";
        fn clear_requests() = "(void)(pnat_req_tick = 0, pnat_req_mask = 0)";
        fn set_live(v: c_int) = "(void)InterlockedExchange(&pnat_live, v)";
        fn is_live() -> c_int = "pnat_is_live()";
        fn authority_stock(controller: Address) -> u8 = "pnat_authority_stock(controller)";
        fn assist_of(controller: Address) -> u8 = "pnat_assist_of(controller)";
        fn player_quiet() -> c_int = "pnat_player_quiet()";
        fn player() -> Address = "pnat_player()";
        fn set_flight_seen(v: c_uint) = "(void)(pnat_flight_seen = v)";
        fn flight_seen() -> c_uint = "pnat_flight_seen";
        fn set_natural(v: c_uint) = "(void)(pnat_natural = v)";
        fn set_assist(v: c_uint) = "(void)(pnat_assist = v)";
        fn set_stop_in_menu(v: c_uint) = "(void)(pnat_stop_in_menu = v)";
        fn count_pass() = "(void)InterlockedIncrement64(&pnat_passes)";
        fn count_ui_pass() = "(void)InterlockedIncrement64(&pnat_ui_passes)";
        fn issued() -> u64 = "stats.issued";
        fn aim_install() -> c_int = "pstk_aim_install()";
        fn aim_uninstall() -> c_int = "pstk_aim_uninstall()";
        fn aim_intact() -> c_int = "pstk_aim_intact()";
        fn aim_installed() -> c_int = "pstk_aim_installed";
        fn view_install() -> c_int = "pview_install()";
        fn view_uninstall() -> c_int = "pview_uninstall()";
        fn view_intact() -> c_int = "pview_intact()";
        fn view_installed() -> c_int = "pview_installed";
        fn foot_uninstall() = "pfoot_uninstall()";
        fn foot_restored() -> c_int = "pfoot_restored";
        fn foot_installed() -> c_int = "pfoot_installed";
        fn foot_armed() -> c_int = "pfoot_armed";
        fn foot_failed() -> c_int = "pfoot_failed";
        fn foot_why() -> CText = "pfoot_why";
        fn foot_check(controller: Address) -> c_int =
            "pfoot_check(stats.issued, controller, &pnat_controller, pnat_ship, pnat_flight_seen, pstk_flight)";
        fn foot_flight_grace(tick: u64) -> c_int = "pfoot_flight_grace(tick)";
        fn foot_pass() -> c_int = "pfoot_pass()";
        fn foot_post_start(tick: u64, controller: Address, ship: Address) -> c_int =
            "pfoot_post_start(tick, controller, ship)";
        fn foot_docked_start(tick: u64, controller: Address, ship: Address) -> c_int =
            "pfoot_docked_start(tick, controller, ship)";
        fn foot_walking_start(tick: u64, controller: Address, ship: Address) -> c_int =
            "pfoot_walking_start(tick, controller, ship)";
        fn vehicle_adopt(tick: u64, controller: Address) -> c_int = "pveh_adopt(tick, controller)";
        fn vehicle_why() -> CText = "pveh_why";
        fn in_suit() -> c_int = "pveh_in_suit";
        fn reload_hold_pass(tick: u64) -> c_int = "uirh_pass(tick)";
        fn reload_hold_uninstall() -> c_int = "uirh_uninstall()";
        fn reload_hold_patched() -> c_int = "uirh_patched";
        fn reload_hold_why() -> CText = "uirh_why";
        fn stock_flight() -> c_uint = "pstk_flight";
        fn stock_slot_mask() -> c_uint = "pstk_slot_mask";
        fn stock_slot() -> c_uint = "pstk_slot";
        fn stock_capturing() -> c_int = "pstk_capturing";
        fn stock_first_apply() -> u64 = "pstk_first_apply";
        fn stock_parked(tick: u64) =
            "(void)(pstk_flight = 0, pstk_flight_known = 1, pstk_capture_start = tick, pstk_first_apply = tick + pilot_delay_for(tick))";
        fn set_replay_phase(v: c_int) = "(void)InterlockedExchange(&pstk_replay_phase, v)";
        fn stock_status(out: *mut c_char, capacity: usize) -> c_int = "pstk_status(out, capacity)";
        fn stock_local_drain() = "pstk_local_drain()";
        fn stock_frame_c(tick: u64, why: *mut CText) -> c_int = "pstk_frame(tick, why)";
        fn early_delay(tick: u64) = "pearly_delay(tick)";
        fn early_stage_c(tick: u64, why: *mut CText) -> c_int = "pearly_stage(tick, why)";
        fn early_note(tick: u64) = "pearly_note(tick)";
        fn pilot_start() -> u64 = "pilot_start";
        fn pilot_stop() -> u64 = "pilot_stop";
        fn pilot_delay() -> u64 = "pilot_delay";
        fn pilot_slot_count() -> c_uint = "pilot_slot_count";
        fn slot_dead(k: c_uint) -> c_int = "pilot_slots[k].dead != 0";
        fn slot_player(k: c_uint) -> c_uint = "pilot_slots[k].player";
        fn slot_object(k: c_uint) -> Address = "pilot_slots[k].object";
        fn controls_owned() -> c_int = "pilot_controls_owned";
        fn controls_ui_hold() -> c_int = "pilot_controls_ui_hold()";
        fn controls_take(refresh: Option<extern "C" fn(c_char)>, counter: *mut u32, contexts: *const u8,
            present: c_int) -> c_int = "pilot_controls_take(refresh, counter, contexts, present)";
        fn controls_check(refresh: Option<extern "C" fn(c_char)>, counter: *mut u32, contexts: *const u8,
            flight: *const u8, authority: Option<extern "C" fn(*mut void) -> u8>, controller: *mut u8,
            present: c_int) -> c_int =
            "pilot_controls_check(refresh, counter, contexts, flight, authority, controller, present)";
        fn controls_release(refresh: Option<extern "C" fn(c_char)>, counter: *mut u32, present: c_int) =
            "pilot_controls_release(refresh, counter, present)";
        fn input_times_apply(c: u64) = "itime_apply(c)";
        fn thread_time_c(now: *mut f64) -> c_int = "pnat_fn.time(now)";
        fn death_armed() -> c_int = "pdeath_armed";
        fn death_pass(tick: u64, controller: Address) -> c_int = "pdeath_pass(tick, controller)";
        fn death_why() -> CText = "pdeath_why";
        fn death_restore() = "pdeath_restore()";
        fn replay_armed() -> c_int = "uirep_armed";
        fn replay_pass(tick: u64) -> c_int = "uirep_pass(tick)";
        fn replay_why() -> CText = "uirep_why";
        fn replay_frame_c(tick: u64, why: *mut CText) -> c_int = "uirep_frame(tick, why)";
        fn replay_target_sweep(player: Address) = "uirep_target_sweep(player)";
        fn replay_restore() = "uirep_restore()";
        fn present_armed() -> c_int = "pres_armed";
        fn present_pass(tick: u64) -> c_int = "pres_pass(tick)";
        fn present_why() -> CText = "pres_why";
        fn present_restore() = "pres_restore()";
        fn body_armed() -> c_int = "pfbody_armed";
        fn body_pass(tick: u64, phase: c_int) -> c_int = "pfbody_pass(tick, phase)";
        fn body_guard(tick: u64) -> c_int = "pfbody_guard(tick)";
        fn body_why() -> CText = "pfbody_why";
        fn body_restore() = "pfbody_restore()";
        fn teleport_armed() -> c_int = "ptele_armed";
        fn teleport_pass(tick: u64) -> c_int = "ptele_pass(tick)";
        fn teleport_why() -> CText = "ptele_why";
        fn teleport_restore() = "ptele_restore()";
        fn foot_slots_armed() -> c_int = "pfslot_armed";
        fn foot_slots_pass(tick: u64) -> c_int = "pfslot_pass(tick)";
        fn foot_slots_frame() = "pfslot_frame()";
        fn foot_slots_why() -> CText = "pfslot_why";
        fn foot_slots_restore() = "pfslot_restore()";
        fn slots_pass(tick: u64) -> c_int = "pslot_pass(tick)";
        fn slots_replay(tick: u64) -> c_int = "pslot_replay(tick)";
        fn slots_why() -> CText = "pslot_why";
        fn slots_restore() = "pslot_restore()";
        fn scan_armed() -> c_int = "scl_armed";
        fn scan_frame_slot_one(now: f64) = "(void)scl_frame_slot(1, now)";
        fn deep_scan_on() -> c_int = "scm_scan_on";
        fn deep_scan_step(player: Address, now: f64) = "(void)scm_scan_step(player, now)";
        fn own_hud_restore() = "ophud_restore()";
        fn own_throttle_restore() = "othr_restore()";
        fn aim_restore() = "paim_restore()";
        fn area_jobs_restore() = "areaj_restore()";
        fn swarm_seed_restore() = "swseed_restore()";
        fn zone_pending_restore() = "zpend_restore()";
        fn anark_watch_restore() = "ankw_restore()";
        fn anim_listeners_restore() = "animl_restore()";
        fn undock_screen_restore() = "udscr_restore()";
        fn faction_present_restore() = "fpres_restore()";
        fn company_accounts_restore() = "cacc_restore()";
        fn escort_present_restore() = "esc_restore()";
        fn order_drag_restore() = "odrag_restore()";
        fn player_colours_restore() = "pcol_restore()";
        fn capture_requests() -> c_int = "pnat_capture_requests";
        fn counter(i: c_uint) -> i64 =
            "(long long)(i == 0 ? pnat_auth_routed : i == 1 ? pnat_auth_natural : i == 2 ? pnat_auth_override : i == 3 ? pnat_vf_hits[0] : i == 4 ? pnat_vf_hits[1] : i == 5 ? pnat_vf_hits[2] : i == 6 ? pnat_space_on : i == 7 ? pnat_space_off : i == 8 ? pnat_cursor_calls : i == 9 ? pnat_windows : i == 10 ? pnat_dispatched[0] : i == 11 ? pnat_dispatched[1] : i == 12 ? pnat_dispatched[2] : i == 13 ? pnat_refused : i == 14 ? pnat_refusal_dropped : i == 15 ? pnat_wrapped : i == 16 ? pnat_req_calls : i == 17 ? pnat_req_records : i == 18 ? pnat_ui_passes : i == 19 ? pnat_passes : pnat_async_failures)";
        fn natural() -> c_uint = "pnat_natural";
        fn assist() -> c_uint = "pnat_assist";
        fn stop_in_menu() -> c_uint = "pnat_stop_in_menu";
    }
    constants {
        PNAT_MODE_STOCK = MODE_STOCK;
        PNAT_SLOTS_ROUTED = ROUTED_SLOTS;
        PNAT_PATCH_COUNT = PATCH_COUNT;
        PILOT_SUPPRESS_LEAD = SUPPRESS_LEAD_TICKS;
        PNAT_FLIGHT = FLIGHT.rva;
        PNAT_AUTOPILOT = AUTOPILOT.rva;
        PNAT_HIGHWAY = HIGHWAY.rva;
        PNAT_STOP_IN_MENU = STOP_IN_MENU.rva;
        PNAT_COUNTER = DEACTIVATIONS.rva;
        PNAT_CONTEXTS = CONTEXTS_REQUESTED.rva;
        PNAT_INPUT = INPUT.rva;
    }
    c_includes {
        "players/input/pilot_native/c_kept.h";
        "players/input/pilot_native/c_shared_suit.h";
    }
}
