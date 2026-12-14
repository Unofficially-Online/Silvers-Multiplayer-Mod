//! What the C unit sees of pilot death while most of it is C (tools/dev/rust_shell.py): the pins, the
//! failure, the events' text, the causes, the guard with every site's install and restore (pilot_native's
//! stop, the pass, death.h's KillEvent), the PILOT_DEATH_STATUS row (pilot_stock's row, the tests) and the
//! Lua methods; the C it reads: the death's whole state (C in both builds: pilot_death/types.h, c_shared.h,
//! the kept parts' own), the kept parts' arming, answers and status parts, pilot inputs' death flags and slot
//! count, pilot stock's arming refusal, pilot collect's part, the stats.
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{Opaque, flag};
use x4::{Address, CText};

use super::status_write::status_c;
use super::suit_wares::SuitMap;
use super::types::{PLAYER_SLOTS, SCAN_POSTS, SUIT_ID, SUIT_WARES, TICK_MAX};
use super::{
    autopilot_bar, cause_note, computer_forward, computer_sites, entry_hooks, entry_sites, guard_install,
    kinds, lua_export, pins_verify, scan, suit_kit, suit_launch, suit_wares, x4_needs, zone,
};

// The nine-argument form of #[return_address], declared in c_kept_entry_hooks.h.
x4::return_address_hook!(x4pdeath_pvehk_fade, entry_hooks::fade, 9);

x4::c_api! {
    module "players/slots/pilot_death" prefix x4pdeath;
    functions {
        fn pdeath_status(out: *mut c_char, capacity: usize) -> c_int = status_c(out, capacity);
        fn pdeath_pins() -> c_int = flag(pins_verify::pins());
        fn pdeath_fail(why: CText) -> c_int = flag(pins_verify::fail(why));
        fn pdeath_event(kind: CText, k: c_uint) = pins_verify::event(kind, k);
        fn pdeath_cause_note(own: *mut c_void, source: *mut c_void, method: c_uint, killer: *mut c_void) =
            cause_note::note(own, source, method, killer);
        fn pdeath_cause_of(k: c_uint, out: *mut CauseRecord, dead_ship: *mut u64) -> c_int =
            flag(cause_note::copy_to(k, out, dead_ship));
        fn pdeath_game_over() = guard_install::game_over();
        fn pdeath_guard_install() -> c_int = flag(guard_install::install());
        fn pdeath_restore() = guard_install::restore();
        fn psuit_entries(map: *const SuitMap) -> *const u8 = suit_wares::entries(map);
        fn psuit_take(list: *mut SuitList, map: *const SuitMap) = suit_wares::take(list, map);
        fn psuit_wares(k: c_uint, list: *mut SuitList) -> c_int = flag(suit_wares::collect(k, list));
        fn psuit_text(list: *const SuitList, out: *mut c_char, capacity: usize) -> usize =
            suit_wares::text(list, out, capacity);
        fn psuit_ammo(k: c_uint, suit: Address) -> c_uint = suit_kit::ammo(k, suit);
        fn pvehk_equip(k: c_uint, suit: Address) = suit_kit::equip(k, suit);
        fn pvehk_launch(k: c_uint, suit: Address, ship: Address) -> c_int =
            flag(suit_launch::launch(k, suit, ship));
        fn pvehk_watch_start(k: c_uint, suit: Address, tick: u64) = suit_launch::start(k, suit, tick);
        fn pvehk_watch_row(k: c_uint, tick: u64) = suit_launch::watch(k, tick);
        #[hook]
        fn pvehk_hazard_click(
            manager: Opaque, sound: Opaque, emitter: Opaque, r9: Opaque, a5: Opaque, a6: Opaque,
            a7: c_int, a8: f32, a9: f32, a10: i16, a11: f64, a12: c_int, a13: Opaque, a14: Opaque,
        ) -> usize = {
            let emitter = computer_forward::emitter(emitter);
            let play = computer_forward::sound();
            play(manager, sound, emitter, r9, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14)
        };
        fn pvehk_computer_of(player: Address) -> Address = computer_forward::computer(player);
        fn pvehk_computer_slot(computer: *const u8) -> c_uint =
            computer_forward::slot(Address::new(computer as usize));
        fn pvehk_computer_slot_by_id(id: u64) -> c_uint = computer_forward::slot_by_id(id);
        #[hook]
        fn pvehk_computer_note(source: Address, event: Address, now: f64) =
            computer_forward::note(source, event, now);
        #[hook]
        fn pvehk_computer_post(source: Address, event: Address, time: f64, immediate: u8) -> usize =
            computer_forward::post(source, event, time, immediate);
        fn pvehk_computer_arm() -> c_int = flag(computer_sites::arm());
        fn pvehk_computer_player_install() = computer_sites::install_player();
        fn pvehk_computer_install() = computer_sites::install();
        fn pvehk_computer_intact() -> c_int = flag(computer_sites::intact());
        fn pvehk_computer_restore() = computer_sites::restore();
        fn pvehk_computer_status(out: *mut c_char, capacity: usize) -> c_int =
            computer_forward::status(out, capacity);
        fn psnd_installed() -> c_int = flag(computer_forward::installed());
        fn psnd_check() -> c_int = flag(computer_forward::check());
        fn pvehk_bar_own() -> c_int = flag(autopilot_bar::own());
        #[hook]
        fn pvehk_bar_show(holder: *mut *mut c_void) =
            autopilot_bar::bar(Address::new(holder as usize), bar_show_disp(), true);
        #[hook]
        fn pvehk_bar_hide(holder: *mut *mut c_void) =
            autopilot_bar::bar(Address::new(holder as usize), bar_hide_disp(), false);
        #[hook]
        fn pvehk_hold_release(controller: Opaque) -> u64 = autopilot_bar::hold(controller, None);
        fn pvehk_hold_take(controller: Opaque, flight: u8) -> u64 =
            autopilot_bar::hold(controller, Some(flight));
        #[hook]
        fn pvehk_hold_stop(controller: Opaque) -> u64 = autopilot_bar::stop(controller);
        fn pvehk_handover_arm() -> c_int = flag(autopilot_bar::arm());
        fn pvehk_hold_install() = autopilot_bar::install_hold();
        fn pvehk_hold_intact() -> c_int = flag(autopilot_bar::hold_intact());
        fn pvehk_hold_restore() -> c_int = flag(autopilot_bar::restore_hold());
        fn pvehk_input_text(out: *mut c_char, capacity: usize) -> c_int =
            autopilot_bar::input_text(out, capacity);
        fn pvehk_bar_install() = autopilot_bar::install();
        fn pvehk_bar_intact() -> c_int = flag(autopilot_bar::intact());
        fn pvehk_bar_restore() -> c_int = flag(autopilot_bar::restore());
        fn conv_running(base: *const u8) -> Address =
            entry_hooks::running(Address::new(base as usize)).unwrap_or(Address::NULL);
        fn conv_cancel(base: *const u8, manager: Opaque) -> u8 =
            entry_hooks::cancel(Address::new(base as usize), manager);
        #[return_address] fn pvehk_menu(name: Opaque, ret: Address) = entry_hooks::menu(name, ret);
        fn pvehk_zone_stored(k: c_uint, out: *mut *mut c_void) -> c_int = flag(zone::stored_into(k, out));
        #[hook] fn pvehk_zone(controller: Opaque) = zone::refresh(controller);
        fn pvehk_scan_slot(player: *const u8) -> c_uint = scan::slot(Address::new(player as usize));
        #[hook] fn pvehk_scan(player: Address, flag: u8) = scan::run(player, flag);
        #[hook] fn pvehk_scan_post(source: Address, event: Address, time: f64, immediate: u8) -> usize =
            scan::post(source, event, time, immediate);
        fn pvehk_scan_posts_install() = scan::install_posts();
        fn pvehk_scan_posts_restore() = scan::restore_posts();
        fn pvehk_fade_install() = entry_sites::FADE.install();
        fn pvehk_fade_restore() = entry_sites::FADE.restore();
        fn pvehk_menu_install() = entry_sites::MENU.install();
        fn pvehk_menu_restore() = entry_sites::MENU.restore();
        fn pvehk_zone_install() = entry_sites::ZONE.install();
        fn pvehk_zone_restore() = entry_sites::ZONE.restore();
        fn pvehk_scan_install() = entry_sites::SCAN.install();
        fn pvehk_scan_restore() = entry_sites::SCAN.restore();
        fn pvehk_now_kind(event: *const u8) -> c_int = flag(kinds::kind(Address::new(event as usize)));
        #[hook] fn pvehk_now_queue(source: Address, event: Address, entry: Opaque, time: f64, flag: u8) =
            kinds::queue(source, event, entry, time, flag);
        #[hook] fn pvehk_objcond_check(
            condition: Opaque, event: Address, values: Opaque, context: Opaque,
        ) -> u8 =
            kinds::check(condition, event, values, context);
        fn pvehk_objcond_swap(expected: Opaque, value: Opaque) -> c_int =
            flag(kinds::swap(Address::new(expected.value()), Address::new(value.value())));
        fn pvehk_now_install() = kinds::install_now();
        fn pvehk_now_overlaps(source: *const c_void, bytes: usize) -> c_int =
            flag(kinds::overlaps(source as usize, bytes));
        fn pvehk_now_unpatch_copy(source: *const c_void, copy: Opaque, bytes: usize) =
            kinds::unpatch(source as usize, copy, bytes);
        fn pvehk_now_restore() = kinds::restore_now();
        fn pvehk_objcond_install() = kinds::install_condition();
        fn pvehk_objcond_restore() = kinds::restore_condition();
        fn pvehk_kinds_arm() -> c_int = flag(kinds::arm());
        fn pvehk_kinds_status(out: *mut c_char, capacity: usize) -> c_int = kinds::status(out, capacity);
    }
    lua {
        lua_shared_listeners = lua_export::shared_listeners;
        lua_autopilot_handover = lua_export::autopilot_handover;
        lua_shared_chains = lua_export::shared_chains;
        lua_shared_kinds = lua_export::shared_kinds;
        lua_computer_forward = lua_export::computer_forward;
        lua_pilot_death = lua_export::pilot_death;
        lua_pilot_death_frame = lua_export::pilot_death_frame;
        lua_pilot_death_cause = lua_export::pilot_death_cause;
        lua_pilot_death_ship = lua_export::pilot_death_ship;
        lua_pilot_death_suit = lua_export::pilot_death_suit;
        lua_pilot_death_home = lua_export::pilot_death_home;
        lua_pilot_death_range = lua_export::pilot_death_range;
        lua_pilot_death_out = lua_export::pilot_death_out;
        lua_pilot_suit_wares = lua_export::pilot_suit_wares;
        lua_pilot_death_status = lua_export::pilot_death_status;
    }
    imports {
        // The life (pilot inputs holds the armed flag and the dead slots' mask).
        fn stage() -> CText = "pdeath_stage";
        fn why() -> CText = "pdeath_why";
        fn armed() -> c_int = "pdeath_armed";
        fn dead() -> c_uint = "pdeath_dead";
        fn delay() -> c_uint = "pdeath_delay";
        fn suit() -> c_int = "pdeath_suit";
        fn guard_installed() -> c_int = "pdeath_guard_installed";
        fn game_overs() -> i64 = "(long long)pdeath_game_overs";
        fn released() -> c_uint = "pdeath_released";
        fn retired() -> c_uint = "pdeath_retired";
        fn slot_count() -> c_uint = "pilot_slot_count";
        // Slot k's death record (pdeath_slots[k - 1]).
        fn slot_state(k: c_uint) -> c_uint = "pdeath_slots[k - 1].state";
        fn slot_deaths(k: c_uint) -> c_uint = "pdeath_slots[k - 1].deaths";
        fn slot_respawns(k: c_uint) -> c_uint = "pdeath_slots[k - 1].respawns";
        fn slot_dead_tick(k: c_uint) -> u64 = "pdeath_slots[k - 1].dead_tick";
        fn slot_in_suit(k: c_uint) -> c_int = "pdeath_slots[k - 1].in_suit";
        fn slot_lost(k: c_uint) -> c_int = "pdeath_slots[k - 1].lost";
        fn slot_out(k: c_uint) -> c_uint = "pdeath_slots[k - 1].out";
        fn slot_losses(k: c_uint) -> c_uint = "pdeath_slots[k - 1].losses";
        // The suited entry, the fade, the seat's menu.
        fn taken_in() -> u64 = "pvehk_taken_in";
        fn enter_installed() -> c_int = "pvehk_enter_installed";
        fn enters() -> i64 = "(long long)pvehk_enters";
        fn enters_else() -> i64 = "(long long)pvehk_enters_else";
        fn aboards() -> i64 = "(long long)pvehk_aboards";
        fn enters_x4() -> i64 = "(long long)pvehk_enters_x4";
        fn board_no_home() -> i64 = "(long long)pvehk_board_no_home";
        fn enters_unscoped() -> i64 = "(long long)pvehk_enters_unscoped";
        fn board_others() -> i64 = "(long long)pvehk_board_others";
        fn fade_installed() -> c_int = "pvehk_fade_installed";
        fn fades_shown() -> i64 = "(long long)pvehk_fades_shown";
        fn fades_kept() -> i64 = "(long long)pvehk_fades_kept";
        fn menu_installed() -> c_int = "pvehk_menu_installed";
        fn menus_shown() -> i64 = "(long long)pvehk_menus_shown";
        fn menus_kept() -> i64 = "(long long)pvehk_menus_kept";
        fn menu_conv() -> c_int = "pvehk_menu_conv";
        fn menu_conv_kept() -> i64 = "(long long)pvehk_menu_conv_kept";
        fn menu_conv_cancelled() -> i64 = "(long long)pvehk_menu_conv_cancelled";
        // MD's events, their deliveries, X4's notices.
        fn events_on() -> c_int = "pvehk_events_on";
        fn events_posted() -> i64 = "(long long)pvehk_events_posted";
        fn events_more() -> c_int = "pvehk_events_more";
        fn events_unscoped() -> i64 = "(long long)pvehk_events_unscoped";
        fn delivered_scoped() -> i64 = "(long long)pvehk_delivered_scoped";
        fn delivered_plain() -> i64 = "(long long)pvehk_delivered_plain";
        fn delivered_inside() -> i64 = "(long long)pvehk_delivered_inside";
        fn delivered_unseated() -> i64 = "(long long)pvehk_delivered_unseated";
        fn kill_installed() -> c_int = "pvehk_did_sites[PVEHK_DID_KILL].installed";
        fn kill_told() -> i64 = "(long long)pvehk_did_sites[PVEHK_DID_KILL].told";
        fn leak_installed() -> c_int = "pvehk_did_sites[PVEHK_DID_LEAK].installed";
        fn leak_told() -> i64 = "(long long)pvehk_did_sites[PVEHK_DID_LEAK].told";
        fn did_installed() -> c_int = "pvehk_did_installed()";
        fn did_sites() -> c_int = "(int)PVEHK_DID_SITES";
        fn did_told() -> i64 = "pvehk_did_told()";
        fn did_seen(out: *mut c_char, capacity: usize) -> c_int = "pvehk_did_seen(out, capacity)";
        // Pilot collect's part, the due events, the shared listeners, the computer's and the places' parts.
        fn collect_status(out: *mut c_char, capacity: usize) -> c_int = "pkup_status(out, capacity)";
        fn due_installed() -> c_int = "pvehk_due_installed";
        fn due_batched() -> i64 = "(long long)pvehk_due_batched";
        fn due_why() -> CText = "pvehk_due_why";
        fn forward_on() -> c_int = "pvehk_forward_on";
        fn forward_events() -> i64 = "(long long)pvehk_forward_events";
        fn forward_calls() -> i64 = "(long long)pvehk_forward_calls";
        fn forward_owned() -> i64 = "(long long)pvehk_forward_owned";
        fn forward_over() -> i64 = "(long long)pvehk_forward_over";
        fn computer_status(out: *mut c_char, capacity: usize) -> c_int =
            "pvehk_computer_status(out, capacity)";
        fn place_status(out: *mut c_char, capacity: usize) -> c_int = "pvehk_place_status(out, capacity)";
        // The scan, the dock poll, the zone.
        fn scan_installed() -> c_int = "pvehk_scan_installed";
        fn scans_scoped() -> i64 = "(long long)pvehk_scans_scoped";
        fn scans_plain() -> i64 = "(long long)pvehk_scans_plain";
        fn scan_posts_installed() -> c_int = "pvehk_scan_posts_installed";
        fn scan_posts_forwarded() -> i64 = "(long long)pvehk_scan_posts_forwarded";
        fn poll_on() -> c_int = "pvehk_poll_on";
        fn polls() -> i64 = "(long long)pvehk_polls";
        fn poll_entered() -> i64 = "(long long)pvehk_poll_entered";
        fn zone_installed() -> c_int = "pvehk_zone_installed";
        fn zone_own() -> i64 = "(long long)pvehk_zone_own";
        fn zone_none() -> i64 = "(long long)pvehk_zone_none";
        // Slot 1's vehicle, the airlock, the suit kit, the suit's launch.
        fn adopts() -> u64 = "pveh_adopts";
        fn lefts() -> u64 = "pveh_lefts";
        fn in_suit() -> c_int = "pveh_in_suit";
        fn vehicle_aboards() -> u64 = "pveh_aboards";
        fn outs() -> u64 = "pvehk_outs";
        fn homes() -> u64 = "pvehk_homes";
        fn far() -> u64 = "pvehk_far";
        fn weapons() -> u64 = "pvehk_weapons";
        fn equip_faults() -> c_uint = "pvehk_equip_faults";
        fn suit_lists() -> u64 = "psuit_lists";
        fn suit_launchers() -> u64 = "psuit_launchers";
        fn suit_faults() -> c_uint = "psuit_faults";
        fn launches() -> u64 = "pvehk_launches";
        fn launch_skips() -> u64 = "pvehk_launch_skips";
        fn launch_why() -> CText = "pvehk_launch_why";
        fn launch_velocity(i: c_uint) -> f32 = "pvehk_launch_velocity[i]";
        // The arming of the listeners, chains, kinds, hand-over and computer.
        fn forward_arm() -> c_int = "pvehk_forward_arm()";
        fn handover_arm() -> c_int = "pvehk_handover_arm()";
        fn chains_arm() -> c_int = "pvehk_chains_arm()";
        fn kinds_arm() -> c_int = "pvehk_kinds_arm()";
        fn kinds_why() -> CText = "pvehk_kinds_why";
        fn computer_arm() -> c_int = "pvehk_computer_arm()";
        // The death's arming (pilot stock's refusal text), its events, causes and MD's answers.
        fn arm_refuse(why: CText) -> c_int = "pstk_arm_refuse(why)";
        fn arm_why() -> CText = "pstk_arm_why";
        fn arm(delay: c_uint, suit: c_int) -> c_int = "pdeath_arm(delay, suit)";
        fn take_events() -> CText = "pdeath_take_events()";
        fn causes_noted() -> i64 = "(long long)pdeath_causes_noted";
        fn causes_elsewhere() -> i64 = "(long long)pdeath_causes_elsewhere";
        fn ship(k: c_uint, runtime: u64) -> c_int = "pdeath_ship(k, runtime)";
        fn suit_ship(k: c_uint, runtime: u64) -> c_int = "pdeath_suit_ship(k, runtime)";
        // The suit: home, range, the airlock's ask, the wares X4's eject would give it.
        fn home(k: c_uint) -> u64 = "pvehk_home(k)";
        fn range(k: c_uint, meters: f64) -> c_int = "pvehk_range(k, meters)";
        fn ask(k: c_uint, tick: u64) -> c_int = "pvehk_ask(k, tick)";
        fn suit_wares(
            k: c_uint,
            why: *mut CText,
            suit_macro: *mut c_char,
            text: *mut c_char,
            capacity: usize,
            length: *mut usize,
            wares: *mut c_uint,
        ) -> c_int =
            "({ psuit_list l; int r = psuit_wares(k, &l); if (!r) *why = l.why; else (void)memcpy(suit_macro, l.macro, sizeof(l.macro)), *wares = l.n, *length = psuit_text(&l, text, capacity); r; })";
        // The pins: C's table, the answer kept, the eject's ware filter (the suit kit's own check).
        fn pins_checked() -> c_int = "pdeath_pins_checked";
        fn pins_checked_set(answer: c_int) = "(void)(pdeath_pins_checked = answer)";
        fn pin_count() -> c_uint = "(unsigned)(sizeof(pdeath_pin_table) / sizeof(*pdeath_pin_table))";
        fn pin_rva(i: c_uint) -> c_uint = "pdeath_pin_table[i].rva";
        fn pin_size(i: c_uint) -> c_uint = "pdeath_pin_table[i].size";
        fn pin_sha(i: c_uint) -> *const c_char = "pdeath_pin_table[i].sha";
        fn set_pin_failed_rva(rva: c_uint) = "(void)(pin_failed_rva = rva)";
        fn suit_filter_ok() -> c_int = "psuit_filter_ok()";
        fn suit_filter_vtable() -> c_uint = "PSUIT_FILTER_VTABLE";
        // The failure and the events' text.
        fn stage_set(stage: CText) = "(void)(pdeath_stage = stage)";
        fn why_set(why: CText) = "(void)(pdeath_why = why)";
        fn failed_set(on: c_int) = "(void)(pdeath_failed = on)";
        fn events_end() -> *mut c_char = "pdeath_events + pdeath_event_length";
        fn events_room() -> usize = "sizeof(pdeath_events) - pdeath_event_length";
        fn event_length() -> usize = "pdeath_event_length";
        fn event_length_add(n: usize) = "(void)(pdeath_event_length += n)";
        // The causes' records.
        fn slot_runtime(k: c_uint) -> u64 = "pilot_slots[k - 1].runtime";
        fn cause_dead_ship(k: c_uint) -> u64 = "pdeath_cause_ships[k - 1]";
        fn cause_tick(k: c_uint) -> u64 = "pdeath_causes[k - 1].tick";
        fn cause_ship(k: c_uint) -> u64 = "pdeath_causes[k - 1].ship";
        fn cause_killer(k: c_uint) -> u64 = "pdeath_causes[k - 1].killer";
        fn cause_method(k: c_uint) -> c_uint = "pdeath_causes[k - 1].method";
        fn cause_count(k: c_uint) -> c_uint = "pdeath_causes[k - 1].count";
        fn cause_set(k: c_uint, tick: u64, ship: u64, killer: u64, method: c_uint) =
            "(void)(pdeath_causes[k - 1].tick = tick, pdeath_causes[k - 1].ship = ship, pdeath_causes[k - 1].killer = killer, pdeath_causes[k - 1].method = method, ++pdeath_causes[k - 1].count)";
        fn cause_copy(k: c_uint, out: *mut CauseRecord, dead_ship: *mut u64) =
            "(void)(*out = pdeath_causes[k - 1], *dead_ship = pdeath_cause_ships[k - 1])";
        fn causes_noted_add() = "(void)InterlockedIncrement64(&pdeath_causes_noted)";
        fn causes_elsewhere_add() = "(void)InterlockedIncrement64(&pdeath_causes_elsewhere)";
        // The guard: X4's game over call through a stub on the slots' near page; the session's stop.
        fn game_overs_add() = "(void)InterlockedIncrement64(&pdeath_game_overs)";
        fn async_fail(why: CText) = "pnat_async_fail(why)";
        fn guard_installed_set(on: c_int) = "(void)(pdeath_guard_installed = on)";
        fn page() -> Address = "pslot_page";
        fn page_alloc() -> Address = "(pslot_page = pslot_alloc_page())";
        fn guard_site_install() -> c_int =
            "pres_site_install(PDEATH_GAME_OVER_CALL, PDEATH_GAME_OVER, PDEATH_STUB, (void *)pdeath_game_over, pdeath_guard_patched)";
        fn guard_site_uninstall() -> c_int =
            "pres_site_uninstall(PDEATH_GAME_OVER_CALL, PDEATH_GAME_OVER, pdeath_guard_patched)";
        // Every site's install and restore (the kept parts'; pilot collect's); event order's scope calls.
        fn poll_pins() = "(void)pvehk_poll_pins()";
        fn events_pins() = "(void)pvehk_events_pins()";
        fn deliver_scope_set(on: c_int) =
            "(void)(event_order_scope_enter = on ? pvehk_deliver_enter : NULL, event_order_scope_leave = on ? pvehk_deliver_leave : NULL, event_order_scope_forward = on ? pvehk_deliver_forward : NULL)";
        fn enter_install() = "(void)pvehk_enter_install()";
        fn fade_install() = "(void)pvehk_fade_install()";
        fn menu_install() = "(void)pvehk_menu_install()";
        fn zone_install() = "(void)pvehk_zone_install()";
        fn did_install() = "(void)pvehk_did_install()";
        fn collect_install() = "(void)pkup_install()";
        fn scan_install() = "(void)pvehk_scan_install()";
        fn scan_posts_install() = "(void)pvehk_scan_posts_install()";
        fn computer_install() = "(void)pvehk_computer_install()";
        fn due_restore() = "(void)pvehk_due_restore()";
        fn place_restore() = "(void)pvehk_place_restore()";
        fn now_restore() = "(void)pvehk_now_restore()";
        fn objcond_restore() = "(void)pvehk_objcond_restore()";
        fn computer_restore() = "(void)pvehk_computer_restore()";
        fn scan_posts_restore() = "(void)pvehk_scan_posts_restore()";
        fn scan_restore() = "(void)pvehk_scan_restore()";
        fn did_restore() = "(void)pvehk_did_restore()";
        fn collect_restore() = "(void)pkup_restore()";
        fn zone_restore() = "(void)pvehk_zone_restore()";
        fn menu_restore() = "(void)pvehk_menu_restore()";
        fn fade_restore() = "(void)pvehk_fade_restore()";
        fn enter_restore() = "(void)pvehk_enter_restore()";
        // The UI thread, the stats.
        fn accept_ui() -> c_int = "accept_ui()";
        fn issued() -> u64 = "stats.issued";
        // suit_kit_launch: the slot's equipment, the eject's calls and the first second in the suit.
        fn slot_player(k: c_uint) -> Address = "pslots[k].player";
        fn first_player() -> Address = "pslot_p1";
        fn native_base() -> Address = "pnat_base";
        fn can_install() -> c_int = "pvehk_fn.install != NULL";
        fn install_weapon(suit: Address, out: &mut Address, description: *mut u8) =
            "pvehk_fn.install(suit, (void **)out, description)";
        fn description_end(description: *mut u8) = "pvehk_fn.description_end(description)";
        fn group(suit: Address, weapon: Address, group: c_uint, primary: u8) =
            "pvehk_fn.group(suit, weapon, group, primary)";
        fn macro_data(item: Address) -> Address = "pvehk_fn.macro_data(item)";
        fn activate(suit: Address, group: c_uint, primary: u8) = "pvehk_fn.activate(suit, group, primary)";
        fn weapons_add(n: c_uint) = "(void)(pvehk_weapons += n)";
        fn equip_fault() = "(void)++pvehk_equip_faults";
        fn list_init(l: *mut SuitList) = "(void)(memset(l, 0, sizeof(*l)), l->why = \"-\")";
        fn list_why(l: *const SuitList) -> CText = "l->why";
        fn list_error(l: *mut SuitList, why: CText) = "(void)(l->why = why)";
        fn list_macro(l: *mut SuitList) -> *mut u8 = "(unsigned char *)l->macro";
        fn list_count(l: *const SuitList) -> c_uint = "l->n";
        fn ware_at(l: *const SuitList, i: c_uint) -> Address = "(unsigned char *)l->w[i].ware";
        fn ware_id(l: *const SuitList, i: c_uint) -> *const c_char = "l->w[i].id";
        fn ware_id_out(l: *mut SuitList, i: c_uint) -> *mut u8 = "(unsigned char *)l->w[i].id";
        fn ware_count(l: *const SuitList, i: c_uint) -> u32 = "l->w[i].count";
        fn ware_more(l: *mut SuitList, i: c_uint, n: u32) = "(void)(l->w[i].count += n)";
        fn ware_append(l: *mut SuitList, i: c_uint, ware: Address, n: u32) =
            "(void)(l->w[i].ware = ware, l->w[i].count = n, ++l->n)";
        fn ware_swap(l: *mut SuitList, j: c_uint) =
            "({ psuit_ware t = l->w[j]; l->w[j] = l->w[j - 1]; l->w[j - 1] = t; (void)0; })";
        fn can_fill() -> c_int = "psuit_fn.fill && psuit_fn.filter";
        fn equipment_filter() -> Address = "psuit_fn.filter";
        fn character(item: Address) -> Address = "psuit_fn.character(item)";
        fn suit_macro(properties: Address) -> Address = "psuit_fn.suit_macro(properties)";
        fn fill(inventory: Address, map: *mut SuitMap, filter: Address) =
            "psuit_fn.fill(inventory, map, filter, 0)";
        fn built_in(item: Address) -> Address = "(unsigned char *)psuit_fn.built_in(item, 0)";
        fn empty_holder() -> Address = "(unsigned char *)psuit_fn.empty";
        fn properties(item: Address) -> Address = "psuit_fn.component(item)";
        fn can_release() -> c_int = "psuit_fn.release != NULL";
        fn release_map(p: Address, bytes: usize, alignment: c_uint) = "psuit_fn.release(p, bytes, alignment)";
        fn list_ready() = "(void)++psuit_lists";
        fn suit_fault() = "(void)++psuit_faults";
        fn can_load() -> c_int = "psuit_fn.ammo != NULL";
        fn bomb_tag() -> Address = "(unsigned char *)psuit_fn.bomb_tag";
        fn tag_filter(tag: u32) -> Address = "psuit_fn.tag_filter(tag, 0)";
        fn first_child(walk: *mut u8, list: Address) =
            "(void)psuit_fn.first(walk, list, NULL, psuit_fn.mask)";
        fn next_child(walk: *mut u8) = "psuit_fn.next(walk)";
        fn load_ammo(weapon: Address, map: *mut SuitMap, chosen: Address) =
            "(void)psuit_fn.ammo(weapon, map, chosen)";
        fn launchers_add(n: c_uint) = "(void)(psuit_launchers += n)";
        fn launch_ready() -> c_int =
            "pvehk_lf.place && pvehk_lf.velocity && pvehk_lf.linear && pvehk_lf.allocate";
        fn have_velocity() -> c_int = "pvehk_lf.velocity != NULL";
        fn suit_time(out: &mut f64) -> c_int = "pnat_fn.time && pnat_fn.time(out)";
        fn place_suit(ship: Address, pose: *mut f32, v: *mut f32, push: f32, zone: Address, now: f64) =
            "pvehk_lf.place(ship, pose, v, push, zone, now)";
        fn allocate_motion(size: usize, alignment: c_uint) -> Address =
            "pvehk_lf.allocate(size, 0, 0, 0, alignment)";
        fn linear(memory: Address, pose: *const f32, v: *const f32, now: f64) -> Address =
            "pvehk_lf.linear(memory, pose, v, now, 1)";
        fn read_velocity(suit: Address, v: *mut f32, now: f64, zone: Address) =
            "pvehk_lf.velocity(suit, v, now, zone, 0, 1, NULL)";
        fn launch_skip(why: CText) = "(void)(pvehk_launch_why = why, ++pvehk_launch_skips)";
        fn launch_velocity_set(v: *const f32) =
            "(void)memcpy(pvehk_launch_velocity, v, sizeof(pvehk_launch_velocity))";
        fn launch_count() = "(void)(pvehk_launch_why = \"-\", ++pvehk_launches)";
        fn watch_set(i: c_uint, suit: Address, id: u64, until: u64) =
            "(void)(pvehk_watch[i].suit = suit, pvehk_watch[i].id = id, pvehk_watch[i].until = until)";
        fn watch_initial(i: c_uint) = "(void)(pvehk_watch[i].movement = (void *)1)";
        fn watch_suit(i: c_uint) -> Address = "pvehk_watch[i].suit";
        fn watch_until(i: c_uint) -> u64 = "pvehk_watch[i].until";
        fn watch_id(i: c_uint) -> u64 = "pvehk_watch[i].id";
        fn watch_movement(i: c_uint) -> Address = "pvehk_watch[i].movement";
        fn watch_changed(i: c_uint, movement: Address) = "(void)(pvehk_watch[i].movement = movement)";
        fn watch_clear(i: c_uint) = "(void)memset(&pvehk_watch[i], 0, sizeof(pvehk_watch[i]))";
        // computer: scoped signals, the sound emitter, the five sites and the player sound tick check.
        fn moving_player() -> Address = "(unsigned char *)hzc_moving";
        fn click_moved() = "(void)InterlockedIncrement64(&pvehk_clicks_moved)";
        fn click_kept() = "(void)InterlockedIncrement64(&pvehk_clicks_kept)";
        fn sound_test() -> Address = "(unsigned char *)pvehk_sound_test";
        fn speaker_test() -> Address = "(unsigned char *)pvehk_computer_fn";
        fn post_test() -> Address = "(unsigned char *)pvehk_computer_post_test";
        fn computer_on() -> c_int = "pvehk_computer_on";
        fn computer_installed() -> c_int = "pvehk_computer_installed";
        fn seated(k: c_uint) -> c_int = "pslots[k].seated";
        fn computer_seen_add() = "(void)InterlockedIncrement64(&pvehk_computer_seen)";
        fn computer_forwarded_add() = "(void)InterlockedIncrement64(&pvehk_computer_forwarded)";
        fn computer_unscoped_add() = "(void)InterlockedIncrement64(&pvehk_computer_unscoped)";
        fn scope_slot() -> c_uint = "pstk_scope_slot";
        fn scope_enter(k: c_uint) -> c_int = "pslot_enter(k)";
        fn scope_leave(k: c_uint) = "(void)pslot_leave(k)";
        fn forward_computer(k: c_uint, first: Address, event: Address, now: f64) =
            "pvehk_forward_from(k, first, NULL, event, now)";
        fn computer_pins() -> c_int = "pvehk_computer_pins()";
        fn engaged_original() -> c_int =
            "!memcmp(X4P(PVEHK_COMPUTER_ENGAGED), pvehk_computer_movs, 6)";
        fn player_pins() -> c_int = "pvehk_computer_player_pins()";
        fn hazard_original() -> c_int =
            "!memcmp(X4P(PVEHK_COMPUTER_HAZARD), pvehk_computer_hazard_movs, 6)";
        fn player_pins_set(ok: c_int) = "(void)(pvehk_computer_player_pins_ok = ok)";
        fn bar_pins() -> c_int = "pvehk_bar_pins()";
        fn show_original() -> c_int = "!memcmp(X4P(PVEHK_BAR_SHOW), pvehk_bar_original, 8)";
        fn hide_original() -> c_int = "!memcmp(X4P(PVEHK_BAR_HIDE), pvehk_bar_original, 8)";
        fn bar_pins_set(ok: c_int) = "(void)(pvehk_bar_pins_ok = ok)";
        fn bar_reset() = "(void)(pvehk_bar_shown = pvehk_bar_hidden = pvehk_bar_kept = 0)";
        fn computer_reset() =
            "(void)(pvehk_computer_seen = pvehk_computer_forwarded = pvehk_computer_unscoped = 0)";
        fn computer_enable() = "(void)(pvehk_computer_on = 1)";
        fn computer_installed_set(on: c_int) = "(void)(pvehk_computer_installed = on)";
        fn player_pins_ok() -> c_int = "pvehk_computer_player_pins_ok";
        fn hazard_installed() -> c_int = "pvehk_computer_hazard_installed";
        fn hazard_installed_set(on: c_int) = "(void)(pvehk_computer_hazard_installed = on)";
        fn atmosphere_installed() -> c_int = "pvehk_computer_atmosphere_installed";
        fn atmosphere_installed_set(on: c_int) = "(void)(pvehk_computer_atmosphere_installed = on)";
        fn click_installed() -> c_int = "pvehk_hazard_click_installed";
        fn click_installed_set(on: c_int) = "(void)(pvehk_hazard_click_installed = on)";
        fn atmosphere_install() -> c_int =
            "pres_site_install(PVEHK_COMPUTER_ATMOSPHERE, PVEHK_EVENT_POST_NOW,
                PVEHK_COMPUTER_ATMOSPHERE_STUB, (void *)pvehk_computer_post,
                pvehk_computer_atmosphere_patched)";
        fn hazard_install() -> c_int =
            "({ static const unsigned char load[] = {0x48, 0x89, 0xf9, 0x48, 0x89, 0xf2};
                psnd_site_install(PVEHK_COMPUTER_HAZARD, pvehk_computer_hazard_movs, 6,
                    PVEHK_COMPUTER_HAZARD_STUB, load, sizeof(load), (const void *)pvehk_computer_note,
                    PSND_OUT_NONE, 0, pvehk_computer_hazard_movs, 6, PVEHK_COMPUTER_HAZARD_RESUME,
                    pvehk_computer_hazard_patched); })";
        fn hazard_copy() = "(void)memcpy(hzc_post_patched, pvehk_computer_hazard_patched, 6)";
        fn hazard_ours(on: c_int) = "(void)(hzc_post_ours = on)";
        fn click_original() =
            "({ const int32_t rel = X4D(PVEHK_HAZARD_SOUND, PVEHK_HAZARD_CLICK + 5u);
                hzc_click_original[0] = 0xe8; (void)memcpy(hzc_click_original + 1, &rel, 4); })";
        fn click_install() -> c_int =
            "pres_site_install(PVEHK_HAZARD_CLICK, PVEHK_HAZARD_SOUND, PVEHK_HAZARD_CLICK_STUB,
                (void *)pvehk_hazard_click, pvehk_hazard_click_patched)";
        fn click_copy() = "(void)memcpy(hzc_click_patched, pvehk_hazard_click_patched, 5)";
        fn click_ours(on: c_int) = "(void)(hzc_click_ours = on)";
        fn disengaged_install() -> c_int =
            "pres_site_install(PVEHK_COMPUTER_DISENGAGED, PVEHK_EVENT_POST_NOW,
                PVEHK_COMPUTER_DISENGAGED_STUB, (void *)pvehk_computer_post,
                pvehk_computer_disengaged_patched)";
        fn engaged_install() -> c_int =
            "({ static const unsigned char load[] = {0x48, 0x89, 0xf1, 0x4c, 0x89, 0xf2};
                psnd_site_install(PVEHK_COMPUTER_ENGAGED, pvehk_computer_movs, 6,
                    PVEHK_COMPUTER_ENGAGED_STUB, load, sizeof(load), (const void *)pvehk_computer_note,
                    PSND_OUT_NONE, 0, pvehk_computer_movs, 6, PVEHK_COMPUTER_ENGAGED_RESUME,
                    pvehk_computer_engaged_patched); })";
        fn bar_install() = "(void)pvehk_bar_install()";
        fn engaged_intact() -> c_int =
            "!memcmp(X4B(pnat_base, PVEHK_COMPUTER_ENGAGED), pvehk_computer_engaged_patched, 6)";
        fn disengaged_intact() -> c_int =
            "!memcmp(X4B(pnat_base, PVEHK_COMPUTER_DISENGAGED), pvehk_computer_disengaged_patched, 5)";
        fn hazard_intact() -> c_int =
            "!memcmp(X4B(pnat_base, PVEHK_COMPUTER_HAZARD), pvehk_computer_hazard_patched, 6)";
        fn atmosphere_intact() -> c_int =
            "!memcmp(X4B(pnat_base, PVEHK_COMPUTER_ATMOSPHERE), pvehk_computer_atmosphere_patched, 5)";
        fn click_intact() -> c_int =
            "!memcmp(X4B(pnat_base, PVEHK_HAZARD_CLICK), pvehk_hazard_click_patched, 5)";
        fn bar_intact() -> c_int = "pvehk_bar_intact()";
        fn engaged_restore() -> c_int =
            "pview_cas(PVEHK_COMPUTER_ENGAGED, pvehk_computer_engaged_patched, pvehk_computer_movs, 6)";
        fn disengaged_restore() -> c_int =
            "pres_site_uninstall(PVEHK_COMPUTER_DISENGAGED, PVEHK_EVENT_POST_NOW,
                pvehk_computer_disengaged_patched)";
        fn hazard_restore() -> c_int =
            "pview_cas(PVEHK_COMPUTER_HAZARD, pvehk_computer_hazard_patched, pvehk_computer_hazard_movs, 6)";
        fn atmosphere_restore() -> c_int =
            "pres_site_uninstall(PVEHK_COMPUTER_ATMOSPHERE, PVEHK_EVENT_POST_NOW,
                pvehk_computer_atmosphere_patched)";
        fn click_restore() -> c_int =
            "pres_site_uninstall(PVEHK_HAZARD_CLICK, PVEHK_HAZARD_SOUND, pvehk_hazard_click_patched)";
        fn bar_restore() -> c_int = "pvehk_bar_restore()";
        fn computer_seen() -> i64 = "(long long)pvehk_computer_seen";
        fn computer_forwarded() -> i64 = "(long long)pvehk_computer_forwarded";
        fn computer_unscoped() -> i64 = "(long long)pvehk_computer_unscoped";
        fn clicks_moved() -> i64 = "(long long)pvehk_clicks_moved";
        fn clicks_kept() -> i64 = "(long long)pvehk_clicks_kept";
        fn bar_installed() -> c_int = "pvehk_bar_installed";
        fn bar_shown() -> i64 = "(long long)pvehk_bar_shown";
        fn bar_hidden() -> i64 = "(long long)pvehk_bar_hidden";
        fn bar_kept() -> i64 = "(long long)pvehk_bar_kept";
        fn input_text(out: *mut c_char, capacity: usize) -> c_int = "pvehk_input_text(out, capacity)";
        fn hold_installed() -> c_int = "pvehk_hold_installed";
        fn hold_own() -> i64 = "(long long)pvehk_hold_own";
        fn hold_kept() -> i64 = "(long long)pvehk_hold_kept";
        fn hold_steer() -> i64 = "(long long)pvehk_hold_steer";
        fn handover_on() -> c_int = "pvehk_handover_on";
        fn handovers() -> i64 = "(long long)pvehk_handovers";
        fn sound_installed() -> c_int = "pres_sound_installed";
        fn source_installed() -> c_int = "pres_source_installed";
        fn open_installed() -> c_int = "sopen_installed";
        fn sound_intact() -> c_int = "pres_sound_intact()";
        fn source_intact() -> c_int = "pres_source_intact()";
        fn open_intact() -> c_int = "sopen_intact()";
        fn sound_why() -> CText = "psnd_why";
        fn sound_why_set(why: CText) = "(void)(psnd_why = why)";
        // autopilot_bar: the local HUD and flight input, the stop's handover and the four sites.
        fn capture_slot() -> c_uint = "pstk_capture_slot";
        fn presentation_open() -> c_int = "InterlockedCompareExchange(&pres_open, 0, 0)";
        fn bar_show_disp() -> i32 = "pvehk_bar_show_disp";
        fn bar_hide_disp() -> i32 = "pvehk_bar_hide_disp";
        fn bar_shown_add() = "(void)InterlockedIncrement64(&pvehk_bar_shown)";
        fn bar_hidden_add() = "(void)InterlockedIncrement64(&pvehk_bar_hidden)";
        fn bar_kept_add() = "(void)InterlockedIncrement64(&pvehk_bar_kept)";
        fn flight_input() -> Address = "pnat_input";
        fn input_byte(input: Address, at: usize) -> u8 = "((volatile unsigned char *)input)[at]";
        fn input_set(input: Address, at: usize, value: u8) =
            "(void)(((volatile unsigned char *)input)[at] = value)";
        fn steer_byte(input: Address, i: usize) -> u8 =
            "((volatile unsigned char *)input)[pvehk_hold_steer_at[i]]";
        fn take_flight(controller: Opaque, flight: u8) -> u64 = "pvehk_hold_take_fn(controller, flight)";
        fn release_flight(controller: Opaque) -> u64 = "pvehk_hold_release_fn(controller)";
        fn flight_authority(controller: Opaque) -> u8 = "pvehk_hold_authority_fn(controller)";
        fn hold_own_add() = "(void)InterlockedIncrement64(&pvehk_hold_own)";
        fn hold_kept_add() = "(void)InterlockedIncrement64(&pvehk_hold_kept)";
        fn hold_steer_add() = "(void)InterlockedIncrement64(&pvehk_hold_steer)";
        fn highway_test() -> Address = "(unsigned char *)pvehk_handover_highway_test";
        fn handover_add() = "(void)InterlockedIncrement64(&pvehk_handovers)";
        fn handover_enable() = "(void)(pvehk_handover_on = 1)";
        fn release_bind(entry: Address) = "(void)(pvehk_hold_release_fn = (uint64_t (*)(void *))entry)";
        fn take_bind(entry: Address) =
            "(void)(pvehk_hold_take_fn = (uint64_t (*)(void *, unsigned char))entry)";
        fn authority_bind(entry: Address) =
            "(void)(pvehk_hold_authority_fn = (unsigned char (*)(void *))entry)";
        fn release_install() -> c_int =
            "pres_site_install(PVEHK_HOLD_RELEASE, PVEHK_HOLD_RELEASE_FN, PVEHK_HOLD_RELEASE_STUB,
                (void *)pvehk_hold_release, pvehk_hold_release_patched)";
        fn stop_install() -> c_int = "pvehk_hold_stop_install()";
        fn hold_installed_set(on: c_int) = "(void)(pvehk_hold_installed = on)";
        fn release_intact() -> c_int =
            "!memcmp(X4B(pnat_base, PVEHK_HOLD_RELEASE), pvehk_hold_release_patched, 5)";
        fn stop_intact() -> c_int =
            "!memcmp(X4B(pnat_base, PVEHK_HOLD_STOP), pvehk_hold_stop_patched, 7)";
        fn release_restore() -> c_int =
            "pres_site_uninstall(PVEHK_HOLD_RELEASE, PVEHK_HOLD_RELEASE_FN, pvehk_hold_release_patched)";
        fn stop_restore() -> c_int =
            "pview_cas(PVEHK_HOLD_STOP, pvehk_hold_stop_patched, pvehk_hold_stop_original, 7)";
        fn bar_pins_ok() -> c_int = "pvehk_bar_pins_ok";
        fn show_install() -> c_int =
            "pvehk_bar_site_install(PVEHK_BAR_SHOW, PVEHK_BAR_SHOW_STUB, (void *)pvehk_bar_show,
                &pvehk_bar_show_disp, pvehk_bar_show_patched)";
        fn hide_install() -> c_int =
            "pvehk_bar_site_install(PVEHK_BAR_HIDE, PVEHK_BAR_HIDE_STUB, (void *)pvehk_bar_hide,
                &pvehk_bar_hide_disp, pvehk_bar_hide_patched)";
        fn bar_installed_set(on: c_int) = "(void)(pvehk_bar_installed = on)";
        fn show_intact() -> c_int = "!memcmp(X4B(pnat_base, PVEHK_BAR_SHOW), pvehk_bar_show_patched, 8)";
        fn hide_intact() -> c_int = "!memcmp(X4B(pnat_base, PVEHK_BAR_HIDE), pvehk_bar_hide_patched, 8)";
        fn show_restore() -> c_int =
            "pview_cas(PVEHK_BAR_SHOW, pvehk_bar_show_patched, pvehk_bar_original, 8)";
        fn hide_restore() -> c_int =
            "pview_cas(PVEHK_BAR_HIDE, pvehk_bar_hide_patched, pvehk_bar_original, 8)";
        // entry_hooks and scan: the slots' page, entry pins and overrides in the C tests.
        fn fade_site_test() -> c_int = "pvehk_fade_site_test";
        fn tele_fade_site() -> c_int = "ptele_fade_site";
        fn fade_original() -> Address = "(unsigned char *)pvehk_fade_original";
        fn menu_site_test() -> c_int = "pvehk_menu_site_test";
        fn menu_original() -> Address = "(unsigned char *)pvehk_menu_original";
        fn conv_owner() -> c_uint = "cvo_owner_now()";
        fn cancel_override() -> Address = "(unsigned char *)conv_cancel_override";
        fn cancel_pinned() -> c_int =
            "hash_ok(X4B(pnat_base, CONV_CANCEL), CONV_CANCEL_SIZE, CONV_CANCEL_SHA)";
        fn menu_conv_set(on: c_int) = "(void)(pvehk_menu_conv = on)";
        fn zone_original() -> Address = "(unsigned char *)pvehk_zone_original";
        fn zone_slot(controller: Opaque) -> c_uint = "pslot_of(controller)";
        fn zone_frame() -> c_int = "pslot_frame_thread()";
        fn zone_regions() -> c_uint = "(unsigned)VPL_REGION_COUNT";
        fn zone_saved(i: c_uint) -> c_int =
            "vpl_regions[i].base == VPL_BASE_IMAGE && (PSLOT_CLASSES >> vpl_regions[i].cls & 1u)";
        fn zone_offset(i: c_uint) -> c_uint = "vpl_regions[i].offset";
        fn zone_size(i: c_uint) -> c_uint = "vpl_regions[i].size";
        fn zone_length(k: c_uint) -> c_uint = "pslots[k].length";
        fn zone_store(k: c_uint) -> Address = "pslots[k].store";
        fn zone_live(live: Address) -> Address = "*(void *volatile *)live";
        fn zone_live_set(live: Address, value: Address) = "(void)(*(void *volatile *)live = value)";
        fn scan_test() -> Address = "(unsigned char *)pvehk_scan_test";
        fn scan_forward(k: c_uint, event: Address, time: f64) = "pvehk_forward(k, event, time)";
        fn scan_body_pinned() -> c_int =
            "hash_ok(X4B(pnat_base, PVEHK_SCAN_BODY), PVEHK_SCAN_BODY_SIZE, PVEHK_SCAN_BODY_SHA)";
        fn scan_install_site(i: c_uint) -> c_int =
            "pres_site_install(pvehk_scan_post_sites[i], PVEHK_EVENT_POST_NOW, PVEHK_SCAN_POST_STUB,
                               (void *)pvehk_scan_post, pvehk_scan_post_patched[i])";
        fn scan_remove(i: c_uint) -> c_int =
            "pres_site_uninstall(pvehk_scan_post_sites[i], PVEHK_EVENT_POST_NOW, pvehk_scan_post_patched[i])";
        fn scan_count_up() = "(void)pvehk_scan_posts_installed++";
        fn scan_count_down() = "(void)pvehk_scan_posts_installed--";
        fn fades_shown_add() = "(void)InterlockedIncrement64(&pvehk_fades_shown)";
        fn fades_kept_add() = "(void)InterlockedIncrement64(&pvehk_fades_kept)";
        fn menus_shown_add() = "(void)InterlockedIncrement64(&pvehk_menus_shown)";
        fn menus_kept_add() = "(void)InterlockedIncrement64(&pvehk_menus_kept)";
        fn menu_conv_kept_add() = "(void)InterlockedIncrement64(&pvehk_menu_conv_kept)";
        fn menu_conv_cancelled_add() = "(void)InterlockedIncrement64(&pvehk_menu_conv_cancelled)";
        fn zone_none_add() = "(void)InterlockedIncrement64(&pvehk_zone_none)";
        fn zone_own_add() = "(void)InterlockedIncrement64(&pvehk_zone_own)";
        fn scans_plain_add() = "(void)InterlockedIncrement64(&pvehk_scans_plain)";
        fn scans_scoped_add() = "(void)InterlockedIncrement64(&pvehk_scans_scoped)";
        fn scan_posts_forwarded_add() = "(void)InterlockedIncrement64(&pvehk_scan_posts_forwarded)";
        fn fade_mark(on: c_int) = "(void)(pvehk_fade_installed = on)";
        fn fade_pinned() -> c_int =
            "hash_ok(X4B(pnat_base, PVEHK_FADE), PVEHK_FADE_SIZE, PVEHK_FADE_SHA)";
        fn fade_head() -> *const u8 = "pvehk_fade_head";
        fn fade_patched() -> Address = "pvehk_fade_patched";
        fn fade_wrapper() -> *mut c_void = "(void *)pvehk_fade";
        fn menu_mark(on: c_int) = "(void)(pvehk_menu_installed = on)";
        fn menu_pinned() -> c_int =
            "hash_ok(X4B(pnat_base, PVEHK_MENU), PVEHK_MENU_SIZE, PVEHK_MENU_SHA)";
        fn menu_head() -> *const u8 = "pvehk_menu_head";
        fn menu_patched() -> Address = "pvehk_menu_patched";
        fn menu_wrapper() -> *mut c_void = "(void *)pvehk_menu";
        fn zone_mark(on: c_int) = "(void)(pvehk_zone_installed = on)";
        fn zone_pinned() -> c_int =
            "hash_ok(X4B(pnat_base, PVEHK_ZONE), PVEHK_ZONE_SIZE, PVEHK_ZONE_SHA)";
        fn zone_head() -> *const u8 = "pvehk_zone_head";
        fn zone_patched() -> Address = "pvehk_zone_patched";
        fn zone_wrapper() -> *mut c_void = "(void *)pvehk_zone";
        fn scan_mark(on: c_int) = "(void)(pvehk_scan_installed = on)";
        fn scan_pinned() -> c_int =
            "hash_ok(X4B(pnat_base, PVEHK_SCAN), PVEHK_SCAN_SIZE, PVEHK_SCAN_SHA)";
        fn scan_head() -> *const u8 = "pvehk_scan_head";
        fn scan_patched() -> Address = "pvehk_scan_patched";
        fn scan_wrapper() -> *mut c_void = "(void *)pvehk_scan";
        // kinds: immediate posts and the forwarded object condition.
        fn kind(i: c_uint) -> c_uint = "pvehk_now_kinds[i]";
        fn now_installed() -> c_int = "pvehk_now_installed";
        fn now_set(on: c_int) = "(void)(pvehk_now_installed = on)";
        fn now_enter(k: c_uint) -> c_int = "pvehk_place_enter(k)";
        fn now_forward(k: c_uint, event: Address, time: f64) = "pvehk_forward(k, event, time)";
        fn now_test() -> Address = "(unsigned char *)pvehk_now_queue_test";
        fn condition_test() -> Address = "(unsigned char *)pvehk_objcond_check_test";
        fn object_event() -> Address = "pvehk_object_event";
        fn object_from() -> u64 = "pvehk_object_from";
        fn object_to() -> u64 = "pvehk_object_to";
        fn clear_object_event() = "(void)(pvehk_object_event = NULL)";
        fn condition_installed() -> c_int = "pvehk_objcond_installed";
        fn condition_set(on: c_int) = "(void)(pvehk_objcond_installed = on)";
        fn condition_hook() -> Address = "(unsigned char *)pvehk_objcond_check";
        fn kinds_reason(why: CText) = "(void)(pvehk_kinds_why = why)";
        fn now_pin() -> c_int =
            "hash_ok(X4B(pnat_base, PVEHK_NOW_PIN), PVEHK_NOW_PIN_SIZE, PVEHK_NOW_PIN_SHA)";
        fn now_patch() -> c_int =
            "pres_site_install(PVEHK_NOW_SITE, PVEHK_NOW_QUEUE, PVEHK_NOW_STUB, (void *)pvehk_now_queue,
                               pvehk_now_patched)";
        fn now_unpatch() -> c_int =
            "pres_site_uninstall(PVEHK_NOW_SITE, PVEHK_NOW_QUEUE, pvehk_now_patched)";
        fn condition_pin() -> c_int =
            "hash_ok(X4B(pnat_base, PVEHK_OBJCOND_CHECK), PVEHK_OBJCOND_CHECK_SIZE, PVEHK_OBJCOND_CHECK_SHA)";
        fn now_forwarded() -> i64 = "(long long)pvehk_now_forwarded";
        fn now_unscoped() -> i64 = "(long long)pvehk_now_unscoped";
        fn object_rewritten() -> i64 = "(long long)pvehk_object_rewritten";
        fn now_forwarded_add() = "(void)InterlockedIncrement64(&pvehk_now_forwarded)";
        fn now_unscoped_add() = "(void)InterlockedIncrement64(&pvehk_now_unscoped)";
        fn object_rewritten_add() = "(void)InterlockedIncrement64(&pvehk_object_rewritten)";
    }
    constants {
        PILOT_SLOTS = PLAYER_SLOTS;
        PILOT_TICK_MAX = TICK_MAX;
        PVEHK_SCAN_POSTS = SCAN_POSTS;
        PSUIT_WARES = SUIT_WARES;
        PSUIT_ID = SUIT_ID;
        PVEHK_WATCH_TICKS = suit_launch::WATCH_TICKS;
        PVEHK_PUSH = suit_launch::PUSH;
        PVEHK_LINEAR_SIZE = x4_needs::motion_size();
        PVEHK_ZONE_CLASS = x4::data::zone::CLASS_ZONE;
        PSUIT_LAUNCHER = x4::data::weapon::proposed::CLASS_BOMB_LAUNCHER;
        PVEHK_PLAYER_SOUND_INTERFACE = x4::data::component::SOUND_EMITTER;
        PVEHK_HAZARD_SOUND = x4::data::sound::proposed::function::START_14E94F0.rva;
        SPL_SPEAKER = x4::data::player::proposed::function::FIND_SPEAKER.rva;
        PVEHK_EVENT_POST_NOW = x4::data::event_source::function::POST_EVENT.rva;
        PNAT_HIGHWAY = x4::data::player::global::ON_HIGHWAY.rva;
        PVEHK_HOLD_RELEASE_FN = x4::data::player_controller::proposed::function::RELEASE_FLIGHT.rva;
        PVEHK_HOLD_TAKE_FN = x4::data::player_controller::proposed::function::TAKE_FLIGHT.rva;
        PVEHK_HOLD_AUTHORITY_FN = x4::data::player_controller::proposed::function::AGENT_HAS_AUTHORITY.rva;
        PVIEW_PAGE = entry_sites::PAGE_BYTES;
        PVEHK_FADE_STATE = x4::data::renderer::global::FADE_STATE.rva;
        PVEHK_FADE_RET_EJECT = x4::data::player::proposed::EJECT_FADE_RETURN;
        PVEHK_FADE_RET_ENTER = x4::data::player::proposed::ENTER_SHIP_FADE_RETURN;
        PVEHK_FADE_RET_TELEPORT = x4::data::player::proposed::UPDATE_FADE_RETURN;
        CONV_SET = x4::data::conversation_manager::global::SYSTEM_UP.rva;
        CONV_MANAGER = x4::data::conversation_manager::global::INSTANCE_38F0A60.rva;
        CONV_CANCEL = x4::data::conversation_manager::proposed::function::CANCEL.rva;
        PVEHK_ZONE_POINTER = x4::data::universe::global::PLAYER_CONTROLLER_ENVIRONMENT_ZONE.rva;
        PVEHK_FADE = entry_sites::FADE.rva;
        PVEHK_FADE_STUB = entry_sites::FADE.stub;
        PVEHK_FADE_TRAMPOLINE = entry_sites::FADE.trampoline;
        PVEHK_MENU = entry_sites::MENU.rva;
        PVEHK_MENU_STUB = entry_sites::MENU.stub;
        PVEHK_MENU_TRAMPOLINE = entry_sites::MENU.trampoline;
        PVEHK_ZONE = entry_sites::ZONE.rva;
        PVEHK_ZONE_STUB = entry_sites::ZONE.stub;
        PVEHK_ZONE_TRAMPOLINE = entry_sites::ZONE.trampoline;
        PVEHK_SCAN = entry_sites::SCAN.rva;
        PVEHK_SCAN_STUB = entry_sites::SCAN.stub;
        PVEHK_SCAN_TRAMPOLINE = entry_sites::SCAN.trampoline;
        PVEHK_NOW_KINDS = kinds::KINDS;
        PVEHK_NOW_PIN = x4::data::event_source::function::POST_EVENT.rva;
        PVEHK_NOW_SITE = x4::data::event_source::site::POST_EVENT_IMMEDIATE_CALL.rva;
        PVEHK_NOW_QUEUE = x4::data::event_system::function::RECORD_FOR_OBSERVERS.rva;
        PVEHK_OBJCOND_CHECK = x4::data::object_event_condition::function::CHECK.rva;
        PVEHK_OBJCOND_VT = x4::data::object_event_condition::global::VTABLE.rva;
        PVEHK_OBJCOND_SLOT = x4::data::object_event_condition::slot::CHECK_VSLOT.0;
        PVEHK_VALUE_COMPONENT = x4::data::value::TYPE_COMPONENT;
    }
    layouts {
        type psuit_map = SuitMap { storage: storage, capacity: capacity, count: count };
    }
    c_includes {
        "players/slots/pilot_death/c_kept_pins_cause.h";
        "players/slots/pilot_death/c_kept_suit_entry.h";
        "players/slots/pilot_death/c_kept_entry_hooks.h";
        "players/slots/pilot_death/c_kept_md_events.h";
        "players/slots/pilot_death/c_kept_shared_listeners.h";
        "players/slots/pilot_death/c_kept_deliver_seat.h";
        "players/slots/pilot_death/c_kept_notices.h";
        "players/slots/pilot_death/c_kept_scan.h";
        "players/slots/pilot_death/c_kept_autopilot_bar.h";
        "players/slots/pilot_death/c_kept_computer.h";
        "players/slots/pilot_death/c_kept_place.h";
        "players/slots/pilot_death/c_kept_kinds.h";
        "players/slots/pilot_death/c_kept_guard.h";
        "players/slots/pilot_death/c_kept_dying.h";
        "players/slots/pilot_death/c_kept_vehicle1.h";
        "players/slots/pilot_death/c_kept_suit_kit_launch.h";
        "players/slots/pilot_death/c_kept_airlock.h";
        "players/slots/pilot_death/c_kept_pass.h";
    }
    opaque {
        type pdeath_cause_t = CauseRecord;
        type psuit_list = SuitList;
    }
}
