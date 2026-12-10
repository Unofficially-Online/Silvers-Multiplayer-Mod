//! What the C unit sees of cover slots while C code still reads it (tools/dev/rust_shell.py): the keys pilot_stock
//! replays, the four readers the kept C part's entry jumps reach (by these C names), the rows, the Lua methods;
//! the kept C part's variables and X4's function table (c_shared.h), the neighbours' C it reads and calls
//! (pilot_slots, pilot_stock, pilot_native, ui_replay, runtime_ids, pilot_present).
use core::ffi::c_void;

use x4::c::*;
use x4::{Address, CText, data};

use super::state::STATE;
use super::types::{READER_ABILITY, READER_CAN, READER_COVER, READER_COVERABLE, READERS, STOP_REASON};
use super::{answers_resolve, cover_read, keys_apply, lua_export, readers_resolve, status_write, walk_apply};

/// Slots 1..N (pilot_inputs' PILOT_SLOTS; the Rust name differs, FAQ S30).
pub const PLAYER_SLOTS: usize = 8;
/// pilot_stock's record kind of an input action (its PSTK_ACTION).
pub const STOCK_ACTION: u32 = 0;

/// The presentation's player in place of the readers' own pick (tests' pcov_view_test).
pub type ViewFn = extern "C" fn() -> *mut u8;
/// A vfunc of one object answering a byte (has_cover, IsPlayerCoverable).
type ByteFn = extern "C" fn(*mut c_void) -> u8;
/// A vfunc of one object answering an object (cover).
type ObjectFn = extern "C" fn(*mut c_void) -> *mut u8;
/// Object set_cover(object, faction, notify).
type SetCoverFn = extern "C" fn(*mut c_void, *mut c_void, u8);
/// IsClass through the real-class entry (object, class id): X4's bool, its low byte.
type IsClassFn = extern "C" fn(*mut c_void, c_int) -> u8;
/// Ship pilot(ship, &out): the entity at its pilot post, else its aipilot.
type PilotFn = extern "C" fn(*mut c_void, *mut *mut c_void) -> *mut *mut c_void;

/// EXCEPTION_ACCESS_VIOLATION.
const ACCESS_VIOLATION: u32 = 0xC000_0005;

/// A C pointer as an address.
fn at<T>(pointer: *const T) -> Address {
    Address::new(pointer as usize)
}

/// An address as C's `void *`.
fn void(address: Address) -> *mut c_void {
    address.as_c().cast::<c_void>()
}

/// The vfunc at `entry`, called as C calls it (unchecked): a NULL entry raises the access violation C's call
/// through NULL raises, so the key walk's and the row's guards catch it as C's __except does (a deviation only in
/// the fault's address; a panic here would end the process where C counts a fault).
fn entry_fn<F: x4::facts::CFn>(entry: Address, what: &str) -> F {
    if let Some(f) = entry.as_c_fn::<F>() {
        return f;
    }
    x4::guard::raise(ACCESS_VIOLATION);
    panic!("{what}: the access violation of a call through NULL was continued")
}

/// The text at an X4 address (C hands the pointer on; NULL never reaches here).
pub fn text_at(address: Address) -> CText {
    CText::from_c(address.as_c().cast_const().cast::<c_char>())
}

/// The player's has_cover vfunc called.
pub fn call_has_cover(entry: Address, player: Address) -> u8 {
    entry_fn::<ByteFn>(entry, "has_cover")(void(player))
}

/// The player's cover vfunc called.
pub fn call_cover(entry: Address, player: Address) -> Address {
    at(entry_fn::<ObjectFn>(entry, "cover")(void(player)))
}

/// The object's set_cover vfunc called (faction NULL: none).
pub fn call_set_cover(entry: Address, object: Address, faction: Address, notify: u8) {
    entry_fn::<SetCoverFn>(entry, "set_cover")(void(object), void(faction), notify);
}

/// The component's real-class vfunc called.
pub fn call_is_class(entry: Address, component: Address, class: u32) -> u8 {
    entry_fn::<IsClassFn>(entry, "is_real_class")(void(component), class as c_int)
}

/// The ship's IsPlayerCoverable vfunc called.
pub fn call_coverable(entry: Address, ship: Address) -> u8 {
    entry_fn::<ByteFn>(entry, "is_player_coverable")(void(ship))
}

/// The ship's pilot vfunc called with an out word; the pilot it wrote (NULL when none).
pub fn call_pilot(entry: Address, ship: Address) -> Address {
    let mut pilot: *mut c_void = core::ptr::null_mut();
    entry_fn::<PilotFn>(entry, "pilot")(void(ship), &mut pilot);
    at(pilot.cast_const())
}

/// The tests' presentation player.
pub fn call_view(view: ViewFn) -> Address {
    at(view())
}

/// The first handler node of the id in a handler map and the walk's end (pilot_native's pnat_first).
pub fn walk_first(header: Address, id: c_int) -> (Address, Address) {
    let mut upper = Address::NULL;
    let first = walk_first_c(header, id, &mut upper);
    (first, upper)
}

x4::c_api! {
    module "players/slots/cover_slots" prefix x4pcov;
    state {
        pcov_keys: [Volatile<i64>; 2] = STATE.counts.keys;
        pcov_key_slots: [Volatile<i64>; 9] = STATE.counts.key_slots;
        pcov_none: Volatile<i64> = STATE.counts.none;
        pcov_last_state: [u8; 9] = STATE.last_state;
        pcov_own_slot_test: c_uint = STATE.tests.own_slot;
        pcov_view_test: Option<extern "C" fn() -> *mut u8> = STATE.tests.view;
    }
    functions {
        fn pcov_key_replayed(kind: c_uint, id: c_int) -> c_int = c_int::from(walk_apply::key_replayed(kind, id));
        fn pcov_key_walk(header: *mut u8, kind: c_uint, id: c_int, value: u32) =
            walk_apply::key_walk(at(header), kind, id, value);
        fn pcov_cover_key(slot: c_uint, player: *mut u8) = keys_apply::cover_key(slot, at(player));
        fn pcov_stance_key(slot: c_uint) = keys_apply::stance_key(slot);
        fn pcov_ui_ability(id: u64) -> *const c_char = readers_resolve::ability(id).as_ptr();
        fn pcov_ui_coverable(id: u64) -> u8 = readers_resolve::coverable(id);
        fn pcov_ui_can() -> u8 = readers_resolve::can();
        fn pcov_ui_cover() -> *const c_char = readers_resolve::cover().as_ptr();
        fn pcov_coverable_for(player: *mut u8, controllable: *mut u8) -> u8 =
            answers_resolve::coverable_for(at(player), at(controllable));
        fn pcov_can_for(player: *mut u8, now: f64) -> u8 = answers_resolve::can_for(at(player), now);
        fn pcov_faction_id(faction: *const u8) -> *const c_char = cover_read::faction_id(at(faction)).as_ptr();
        fn pcov_load(address: *const u8) -> *mut u8 = at(address).load_plain::<Address>().as_c();
        fn pcov_singleton() -> *mut u8 = cover_read::singleton().as_c();
        fn pcov_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
        fn pcov_look(k: c_uint, out: *mut c_char, capacity: usize) -> c_int =
            row_length(out, capacity, |row| status_write::look(k, row));
    }
    lua {
        lua_cover_slots = lua_export::cover_slots;
        lua_cover_slots_status = lua_export::cover_slots_status;
        lua_cover_slots_look = lua_export::cover_slots_look;
    }
    imports {
        fn installed() -> c_int = "pcov_installed";
        fn base() -> Address = "pcov_base";
        fn why() -> CText = "pcov_why";
        fn coverable_fn() -> Address = "(unsigned char *)pcov_coverable_fn";
        fn pins_checked() -> c_int = "pcov_pins_checked";
        fn set_pins_checked(value: c_int) = "(void)(pcov_pins_checked = value)";
        fn check_pins_image() -> c_int = "pcov_check_pins(image)";
        fn image_loaded() -> c_int = "image != NULL";
        fn fns_init() = "pcov_fns_init()";
        fn fns_ready() -> c_int = "pcov_fn.ability != NULL";
        fn arm() -> c_int = "pcov_arm()";
        fn accept_ui() -> c_int = "accept_ui()";
        fn x4_occupied_ship() -> Address =
            "({ void *out = NULL; pcov_fn.occupied(NULL, &out); (unsigned char *)out; })";
        fn x4_ability(player: Address, ship: Address) -> Address = "pcov_fn.ability(player, ship)";
        fn x4_defaults(definition: Address) -> Address = "pcov_fn.defaults(definition)";
        fn x4_stance_can(ship: Address) -> u8 = "pcov_fn.stance_can(ship)";
        fn x4_stance_set(ship: Address, stance: Address) = "pcov_fn.stance_set(ship, stance)";
        fn x4_stance_off(ship: Address) = "pcov_fn.stance_off(ship)";
        fn x4_notice(owner: Address, action: c_int, state: c_int, kind: c_int, data: Address) =
            "pcov_fn.notice(owner, action, state, kind, data)";
        fn x4_ctrl_defaults(definition: Address) -> Address = "pcov_fn.ctrl_defaults(definition)";
        fn x4_reader_ability(id: u64) -> CText =
            "((const char *(*)(uint64_t))pcov_original[PCOV_R_ABILITY])(id)";
        fn x4_reader_coverable(id: u64) -> u8 =
            "((unsigned char (*)(uint64_t))pcov_original[PCOV_R_COVERABLE])(id)";
        fn x4_reader_can() -> u8 = "((unsigned char (*)(void))pcov_original[PCOV_R_CAN])()";
        fn x4_reader_cover() -> CText = "((const char *(*)(void))pcov_original[PCOV_R_COVER])()";
        fn capture_slot() -> c_uint = "pstk_capture_slot";
        fn scope_slot() -> c_uint = "pstk_scope_slot";
        fn present_slot() -> c_uint = "pres_slot";
        fn ui_thread() -> c_uint = "ui_thread";
        fn local_phase() -> c_int = "uirep_local_phase()";
        fn replaying() -> c_int = "(int)InterlockedCompareExchange(&uirep_replaying, 0, 0)";
        fn probe_frame() -> c_int = "(int)InterlockedCompareExchange(&rid_probe_frame, 0, 0)";
        fn p1() -> Address = "pslot_p1";
        fn slot_player(k: c_uint) -> Address = "pslots[k].player";
        fn slot_seated(k: c_uint) -> c_int = "pslots[k].seated != 0";
        fn slot_ship(k: c_uint) -> Address = "(unsigned char *)pslots[k].ship";
        fn component(id: u64) -> Address = "(unsigned char *)uirep_component(id)";
        fn time_now(now: &mut f64) -> c_int = "pnat_time_tls(now)";
        fn walk_first_c(header: Address, id: c_int, upper: &mut Address) -> Address =
            "(unsigned char *)pnat_first((pnat_node *)header, id, (pnat_node **)upper)";
        fn walk_next(node: Address) -> Address = "(unsigned char *)pnat_next((pnat_node *)node)";
        fn node_handler(node: Address) -> Address = "(unsigned char *)((pnat_node *)node)->handler";
        fn stock_call(handler: Address, kind: c_uint, id: c_int, value: u32) = "pstk_call(handler, kind, id, value)";
    }
    constants {
        PCOV_STOP_REASON = STOP_REASON;
        PCOV_READS = READERS;
        PCOV_R_ABILITY = READER_ABILITY;
        PCOV_R_COVERABLE = READER_COVERABLE;
        PCOV_R_CAN = READER_CAN;
        PCOV_R_COVER = READER_COVER;
        PILOT_SLOTS = PLAYER_SLOTS;
        PSTK_ACTION = STOCK_ACTION;
        PCOV_KEY_COVER = data::input::proposed::ACTION_TOGGLE_COVER;
        PCOV_KEY_STANCE = data::input::proposed::ACTION_TOGGLE_STANCE;
        PCOV_HANDLER = data::player::proposed::function::INPUT_ACTION_HANDLER.rva;
        PCOV_NOTICE_OWNER = data::input::global::FEEDBACK_MANAGER.rva;
        PCOV_NOTICE_DATA = data::string::global::EMPTY_STRING.rva;
        PCOV_UNIVERSE = data::universe::global::INSTANCE.rva;
        PCOV_COOLDOWN_KEY = data::blackboard::global::KEY_PLAYER_COVER_COOLDOWN.rva;
        PCOV_SLOT_HAS_COVER = data::entity::slot::HAS_COVER_VSLOT.0;
        PCOV_SLOT_COVER = data::entity::slot::COVER_VSLOT.0;
        PCOV_SLOT_SET_COVER = data::object::slot::SET_COVER_VSLOT.0;
        PCOV_SLOT_COVERABLE = data::controllable::slot::IS_PLAYER_COVERABLE_VSLOT.0;
        PCOV_SLOT_IS_CLASS = data::component::slot::IS_REAL_CLASS.0;
        PCOV_SLOT_PILOT = data::ship::slot::PILOT_VSLOT.0;
        PCOV_PLAYER_LAST = data::player::LAST_COVER_FACTION;
        PCOV_PLAYER_COVER = data::entity::COVER;
        PCOV_OBJECT_COVER = data::object::COVER;
        PCOV_BLACKBOARD = data::entity::BLACKBOARD;
        PCOV_SHIP_MACRO = data::component::MACRO;
        PCOV_SHIP_STANCE = data::ship::STANCE;
        PCOV_DEF_STANCES = data::ship_defaults::proposed::STANCES;
        PCOV_DEF_STANCE_NONE = data::ship_defaults::proposed::STANCE_WRAPS;
        PCOV_CTRL_ALLOWED = data::controllable_defaults::proposed::PLAYER_COVER_ALLOWED;
        PCOV_CLASS_SHIP = data::class_id::proposed::SHIP;
        PCOV_CLASS_CONTROLLABLE = data::controllable::proposed::CLASS_CONTROLLABLE;
    }
    c_includes {
        "players/slots/cover_slots/c_kept.h";
    }
}
