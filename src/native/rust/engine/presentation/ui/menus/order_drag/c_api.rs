//! What the C unit sees of order drag while C code still reads it (tools/dev/rust_shell.py), and what it asks of
//! C: the entry's first bytes (order_drag/c_shared.h, the tests read them), the pin, pilot_slots' page, the UI
//! replay's component lookup, X4's class test through the component's vtable, the test seams' calls.
use core::ffi::{c_int, c_void};

use x4::c::*;
use x4::patch::CodePage;
use x4::{Address, CText, data};

use super::state::STATE;
use super::types::*;
use super::{drag_set, entry_install, entry_restore, location_resolve, lua_export};

/// X4's order location function (C's odrag_fn): (definition, &components, position, radius, planned, order) ->
/// found.
pub type LocationFn =
    extern "C" fn(*mut c_void, *mut *mut *mut c_void, *mut f32, *mut f32, u8, *const u32) -> u8;
/// The tests' component of an ID.
pub type ComponentFn = extern "C" fn(u64) -> *mut u8;
/// The tests' ship class test.
pub type ShipFn = extern "C" fn(*mut u8) -> c_int;

/// One call of the location function, its pointers as addresses.
pub struct LocationCall {
    /// The order definition.
    pub definition: Address,
    /// Where X4's answer puts its component list (begin, end).
    pub components: Address,
    /// Where X4's answer puts the place (three floats).
    pub position: Address,
    /// Where X4's answer puts the radius.
    pub radius: Address,
    /// The planned flag.
    pub planned: u8,
    /// The order's script value (type, then the order's ID).
    pub order: Address,
}

/// The hook X4's entry jumps to (via the stub): the call as addresses, then the answer.
pub extern "C" fn location_hook(
    definition: *mut c_void,
    components: *mut *mut *mut c_void,
    position: *mut f32,
    radius: *mut f32,
    planned: u8,
    order: *const u32,
) -> u8 {
    location_resolve::location(&LocationCall {
        definition: Address::new(definition as usize),
        components: Address::new(components as usize),
        position: Address::new(position as usize),
        radius: Address::new(radius as usize),
        planned,
        order: Address::new(order as usize),
    })
}

/// X4's own function for `call`: the test's, else the trampoline on the page (X4's first instruction, then X4).
pub fn call_original(call: &LocationCall) -> u8 {
    let original = STATE.original_test.get().unwrap_or_else(|| {
        let trampoline = page().and_then(|page| page.address_at(TRAMPOLINE)).expect("odrag trampoline");
        trampoline.as_c_fn::<LocationFn>().expect("odrag trampoline")
    });
    original(
        call.definition.as_c().cast(),
        call.components.as_c().cast(),
        call.position.as_c().cast(),
        call.radius.as_c().cast(),
        call.planned,
        call.order.as_c().cast_const().cast(),
    )
}

/// The test's component of `id`.
pub fn component_by_test(test: ComponentFn, id: u64) -> Address {
    Address::new(test(id) as usize)
}

/// The test's ship class answer for `component`.
pub fn ship_by_test(test: ShipFn, component: Address) -> c_int {
    test(component.as_c())
}

/// The module's near page, None before it is found.
pub fn page() -> Option<CodePage<PAGE>> {
    CodePage::from_c(STATE.page.get().as_c())
}

/// X4's first five bytes of the entry (odrag_head).
pub fn entry_head() -> [u8; ENTRY_BYTES] {
    let mut head = [0u8; ENTRY_BYTES];
    copy_head(head.as_mut_ptr());
    head
}

x4::c_api! {
    module "presentation/ui/menus/order_drag" prefix x4odrag;
    state {
        odrag_page: Address = STATE.page;
        odrag_installed: c_int = STATE.installed;
        odrag_why: CText = STATE.why;
        odrag_order: Volatile<u64> = STATE.order;
        odrag_at: Volatile<u64> = STATE.at;
        odrag_place: [f32; 3] = STATE.place;
        odrag_drawn: Volatile<i64> = STATE.drawn;
        odrag_original_test: Option<extern "C" fn(*mut c_void, *mut *mut *mut c_void, *mut f32, *mut f32, u8, *const u32) -> u8> = STATE.original_test;
        odrag_component_test: Option<extern "C" fn(u64) -> *mut u8> = STATE.component_test;
        odrag_ship_test: Option<extern "C" fn(*mut u8) -> c_int> = STATE.ship_test;
    }
    functions {
        fn odrag_location(definition: *mut c_void, components: *mut *mut *mut c_void, position: *mut f32, radius: *mut f32, planned: u8, order: *const u32) -> u8 = location_hook(definition, components, position, radius, planned, order);
        fn odrag_clear() = drag_set::clear();
        fn odrag_set(ship: u64, index: u32, at: u64, place: *const f32) -> c_int = flag(drag_set::set(ship, index, at, refer_slice(place, 3).try_into().expect("odrag_set place")));
        fn odrag_pins() -> c_int = flag(entry_install::pins());
        fn odrag_arm() -> c_int = flag(entry_install::arm());
        fn odrag_restore() = entry_restore::restore();
    }
    lua {
        lua_order_drag_arm = lua_export::order_drag_arm;
        lua_order_drag = lua_export::order_drag;
    }
    imports {
        fn accept_ui() -> c_int = "accept_ui()";
        fn image_base() -> Address = "pnat_base";
        fn alloc_page() -> Address = "pslot_alloc_page()";
        fn component_of(id: u64) -> Address = "uirep_component(id)";
        fn ship_class_test(vtable: Address, component: Address) -> c_int = "(int)(((unsigned char (*)(void *, int))((void **)vtable)[0x11e0u / 8u])(component, ODRAG_SHIP_CLASS) != 0)";
        fn location_pin_holds() -> c_int = "hash_ok(X4B(pnat_base, ODRAG_LOCATION), ODRAG_LOCATION_SIZE, ODRAG_LOCATION_SHA)";
        fn copy_head(out: *mut u8) = "(void)memcpy(out, odrag_head, 5)";
    }
    constants {
        ODRAG_LOCATION = data::order::proposed::function::DEFINITION_LOCATION.rva;
        ODRAG_QUEUE = data::controllable::ORDERS;
        ODRAG_DEFAULT = data::controllable::DEFAULT_ORDER;
        ODRAG_ORDER_ID = data::order::proposed::ID;
        ODRAG_VALUE_ORDER = data::value::proposed::SCRIPT_VALUE_TYPE_ORDER;
        ODRAG_STUB = STUB;
        ODRAG_TRAMPOLINE = TRAMPOLINE;
        PVIEW_PAGE = PAGE;
    }
}
