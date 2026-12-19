//! The suit's equipment and start: X4's functions they call (C's pvehk_fn, pvehk_lf, psuit_fn: taken from the
//! running image at the arming, or a C test's fakes), the eject's operands with the check of its ware filter,
//! the counters of the status row and the watch rows of a suit's first second. The C tests read and fill all of
//! it by the C names (c_api.rs state).
use core::ffi::{c_int, c_uint};

use x4::data::{
    component, component_filter, inventory, linear_velocity_controller, r#macro, memory, player, s_mem, ship,
    suit_exit, ware_filter, ware_filter_by_equipment, weapon,
};
use x4::{Address, CText, Cell, image};

use super::suit_wares::SuitMap;
use super::types::PLAYER_SLOTS;
use super::x4_needs;

/// X4's eject place and push (ship, out pose, out velocity, push m/s, zone, time).
pub type PlaceFn = extern "C" fn(Address, *mut f32, *mut f32, f32, Address, f64);
/// X4's velocity of a component (component, out 8 floats, time, space, 0, 1, NULL).
pub type VelocityFn = extern "C" fn(Address, *mut f32, f64, Address, u8, u8, Address);
/// X4's linear velocity controller's constructor (memory, pose, velocity, time, 1).
pub type LinearFn = extern "C" fn(Address, *const f32, *const f32, f64, c_int) -> Address;
/// SMem::Allocate(size, -, -, -, alignment).
pub type AllocateFn = extern "C" fn(usize, usize, usize, usize, c_uint) -> Address;
/// X4's first weapon of a component's walk (walk, list, unused, mask).
pub type FirstFn = extern "C" fn(*mut u8, Address, Address, Address) -> Address;

/// C's pvehk_functions: X4's functions that give a suit its weapon groups.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct KitFunctions {
    /// The ship's weapon of a macro, or none: (ship, out weapon, install description).
    pub install: Option<extern "C" fn(Address, *mut Address, *mut u8)>,
    /// A weapon into a weapon group: (ship, weapon, group, primary).
    pub group: Option<extern "C" fn(Address, Address, c_uint, u8)>,
    /// The active group: (ship, group, primary).
    pub activate: Option<extern "C" fn(Address, c_uint, u8)>,
    /// A ship macro's data (its group counts).
    pub macro_data: Option<extern "C" fn(Address) -> Address>,
    /// The end of an install description.
    pub description_end: Option<extern "C" fn(*mut u8)>,
}

/// C's pvehk_launch_fns: X4's functions that start a suit as the eject does.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct LaunchFunctions {
    /// The eject's place and push: (ship, out pose, out velocity, push m/s, zone, time).
    pub place: Option<PlaceFn>,
    /// A component's velocity: (component, out 8 floats, time, space, 0, 1, NULL).
    pub velocity: Option<VelocityFn>,
    /// A linear velocity controller made in `memory`: (memory, pose, velocity, time, 1).
    pub linear: Option<LinearFn>,
    /// SMem::Allocate(size, -, -, -, alignment).
    pub allocate: Option<AllocateFn>,
}

/// X4's cached child filter of a class (object, &class id, then the eject's 13 flags and words).
pub type ChildFilterFn =
    extern "C" fn(Address, *const u32, u8, u8, u64, u8, u8, u8, u8, u8, u8, u8, u8, u8, u64) -> Address;

/// C's pvehk_exit_state: X4's functions of the eject's later steps (the suit's path, the ship's suit hatch) and
/// their counts.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ExitState {
    /// An object's path: (object, 1), NULL none.
    pub path_of: Option<extern "C" fn(Address, u8) -> Address>,
    /// A flight assist order on an object's path: (object, on).
    pub assist: Option<extern "C" fn(Address, u8)>,
    /// A forced reference order on a path: (path, component id).
    pub reference: Option<extern "C" fn(Address, u64)>,
    /// The hatch filter: see ChildFilterFn.
    pub filter: Option<ChildFilterFn>,
    /// An object's first child through a filter: (object, &out, filter).
    pub first: Option<extern "C" fn(Address, *mut Address, Address)>,
    /// A hatch takes a suit: (hatch, suit).
    pub admit: Option<extern "C" fn(Address, Address)>,
    /// A hatch opens with its door animation: (hatch).
    pub open: Option<extern "C" fn(Address)>,
    /// The hatch's class id (a u32 of X4's).
    pub hatch_class: Address,
    /// The later steps given, hatches opened, ships without one.
    pub counts: [u64; 3],
}

/// C's psuit_functions: X4's functions and the eject's operands that list a suit's wares and load its bombs.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SuitFunctions {
    /// A character macro's properties.
    pub character: Option<extern "C" fn(Address) -> Address>,
    /// ...its spacesuit macro.
    pub suit_macro: Option<extern "C" fn(Address) -> Address>,
    /// A macro's built-in connection macros: {begin, end} of macro pointers.
    pub built_in: Option<extern "C" fn(Address, u8) -> Address>,
    /// A component macro's properties.
    pub component: Option<extern "C" fn(Address) -> Address>,
    /// An inventory's wares through a filter into a ware map: (inventory, map, filter, add).
    pub fill: Option<extern "C" fn(Address, *mut SuitMap, Address, u8)>,
    /// The filter of a tag (cached): (tag, flag).
    pub tag_filter: Option<extern "C" fn(u32, u8) -> Address>,
    /// A launcher's ammunition from a ware map: (weapon, map, ware).
    pub ammo: Option<extern "C" fn(Address, *mut SuitMap, Address) -> Address>,
    /// A component's weapons, the first: (walk, list, unused, mask).
    pub first: Option<FirstFn>,
    /// ...the next.
    pub next: Option<extern "C" fn(*mut u8)>,
    /// A ware map's storage freed: (memory, bytes, alignment).
    pub release: Option<extern "C" fn(Address, usize, c_uint)>,
    /// The eject's ware filter "tagged equipment".
    pub filter: Address,
    /// The eject's bomb tag id (a u32 in the image).
    pub bomb_tag: Address,
    /// The holder of the empty connection's macro.
    pub empty: Address,
    /// The eject's weapon walk mask.
    pub mask: Address,
}

/// C's pvehk_watch_slot: a suit's first second after its exit.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct WatchRow {
    /// The suit (NULL: no watch).
    pub suit: Address,
    /// Its runtime id at the start.
    pub id: u64,
    /// The last tick of the watch.
    pub until: u64,
    /// Its movement controller as last seen (1 at the start: none seen yet).
    pub movement: Address,
}

impl WatchRow {
    /// No watch (C's memset).
    const NONE: Self = Self { suit: Address::NULL, id: 0, until: 0, movement: Address::NULL };
}

/// The suit's part of the state, C's statics in their types.
#[repr(C, align(16))]
pub struct State {
    /// C's pvehk_lf.
    pub launch: Cell<LaunchFunctions>,
    /// C's pvehk_fn.
    pub kit: Cell<KitFunctions>,
    /// C's pvehk_weapons: weapons grouped.
    pub weapons: Cell<u64>,
    /// C's pvehk_equip_faults.
    pub equip_faults: Cell<c_uint>,
    /// C's psuit_fn.
    pub suit: Cell<SuitFunctions>,
    /// C's psuit_lists: ware lists made.
    pub lists: Cell<u64>,
    /// C's psuit_launchers: launchers loaded.
    pub launchers: Cell<u64>,
    /// C's psuit_faults.
    pub suit_faults: Cell<c_uint>,
    /// C's pvehk_launches: suits started.
    pub launches: Cell<u64>,
    /// C's pvehk_launch_skips.
    pub launch_skips: Cell<u64>,
    /// C's pvehk_launch_velocity: the last start's velocity.
    pub launch_velocity: Cell<[f32; 3]>,
    /// C's pvehk_launch_why: the last skip's why.
    pub launch_why: Cell<CText>,
    /// C's pvehk_watch: per slot, its suit's first second.
    pub watch: Cell<[WatchRow; PLAYER_SLOTS as usize]>,
    /// C's pvehk_x.
    pub exit: Cell<ExitState>,
}

/// The one state.
pub static STATE: State = State {
    launch: Cell::new(LaunchFunctions { place: None, velocity: None, linear: None, allocate: None }),
    kit: Cell::new(KitFunctions {
        install: None,
        group: None,
        activate: None,
        macro_data: None,
        description_end: None,
    }),
    weapons: Cell::new(0),
    equip_faults: Cell::new(0),
    suit: Cell::new(SuitFunctions {
        character: None,
        suit_macro: None,
        built_in: None,
        component: None,
        fill: None,
        tag_filter: None,
        ammo: None,
        first: None,
        next: None,
        release: None,
        filter: Address::NULL,
        bomb_tag: Address::NULL,
        empty: Address::NULL,
        mask: Address::NULL,
    }),
    lists: Cell::new(0),
    launchers: Cell::new(0),
    suit_faults: Cell::new(0),
    launches: Cell::new(0),
    launch_skips: Cell::new(0),
    launch_velocity: Cell::new([0.0; 3]),
    launch_why: Cell::new(CText::of(c"-")),
    watch: Cell::new([WatchRow::NONE; PLAYER_SLOTS as usize]),
    exit: Cell::new(ExitState {
        path_of: None,
        assist: None,
        reference: None,
        filter: None,
        first: None,
        admit: None,
        open: None,
        hatch_class: Address::NULL,
        counts: [0; 3],
    }),
};

/// The running address a rip-relative operand of the eject reaches (C's psuit_operand): the instruction at the
/// 9.00 RVA `rva`, its rel32 at `+field`, `length` bytes long.
fn operand(rva: u32, field: u32, length: u32) -> Address {
    let rel = image::address(rva + field).load_plain::<i32>();
    image::address(rva + length).offset(rel as usize)
}

/// The eject's ware filter is "tagged equipment" (C's psuit_filter_ok): its vtable and that vtable's test.
pub fn filter_ok() -> bool {
    let filter = operand(player::proposed::EJECT_EQUIPMENT_FILTER_LEA, 3, 7); // lea r8,[rip+d32]
    let Some(vtable) = filter.read::<Address>() else {
        return false;
    };
    vtable == image::address(ware_filter_by_equipment::global::VTABLE.rva)
        && vtable.offset(x4_needs::filter_test_slot() * 8).load_plain::<Address>()
            == image::address(ware_filter_by_equipment::proposed::rva::TEST)
}

/// The weapon groups' and the start's functions from the running image (C's pvehk_use_image).
pub fn kit_use_image() {
    STATE.kit.set(KitFunctions {
        install: Some(ship::proposed::function::FIND_WEAPON_OF_MACRO.as_c_fn()),
        group: Some(ship::proposed::function::WEAPON_TO_GROUP.as_c_fn()),
        activate: Some(ship::proposed::function::ACTIVATE_WEAPON_GROUP.as_c_fn()),
        macro_data: Some(r#macro::proposed::function::SHIP_MACRO_DATA.as_c_fn()),
        description_end: Some(component_filter::proposed::function::DESTROY.as_c_fn()),
    });
    STATE.launch.set(LaunchFunctions {
        place: Some(ship::proposed::function::EJECT_PLACE.as_c_fn()),
        velocity: Some(component::proposed::function::VELOCITY.as_c_fn()),
        linear: Some(linear_velocity_controller::proposed::function::CONSTRUCT.as_c_fn()),
        allocate: Some(memory::function::ALLOCATE.as_c_fn()),
    });
    STATE.exit.set(ExitState {
        path_of: Some(suit_exit::proposed::function::PATH_OF.as_c_fn()),
        assist: Some(suit_exit::proposed::function::PATH_FLIGHT_ASSIST.as_c_fn()),
        reference: Some(suit_exit::proposed::function::PATH_FORCED_REFERENCE.as_c_fn()),
        filter: Some(suit_exit::proposed::function::CHILD_FILTER.as_c_fn()),
        first: Some(suit_exit::proposed::function::FIRST_CHILD.as_c_fn()),
        admit: Some(suit_exit::proposed::function::HATCH_ADMIT.as_c_fn()),
        open: Some(suit_exit::proposed::function::HATCH_OPEN.as_c_fn()),
        hatch_class: image::address(suit_exit::proposed::global::HATCH_CLASS.rva),
        ..STATE.exit.get()
    });
}

/// The wares' and bombs' functions and the eject's operands from the running image (C's psuit_use_image).
pub fn suit_use_image() {
    STATE.suit.set(SuitFunctions {
        character: Some(r#macro::proposed::function::CHARACTER_MACRO_PROPERTIES.as_c_fn()),
        suit_macro: Some(r#macro::proposed::function::CHARACTER_SPACESUIT_MACRO.as_c_fn()),
        built_in: Some(r#macro::proposed::function::BUILT_IN_CONNECTIONS.as_c_fn()),
        component: Some(r#macro::proposed::function::COMPONENT_MACRO_PROPERTIES.as_c_fn()),
        fill: Some(inventory::proposed::function::FILL_WARES.as_c_fn()),
        tag_filter: Some(ware_filter::proposed::function::OF_TAG.as_c_fn()),
        ammo: Some(weapon::proposed::function::LAUNCHER_SET_AMMUNITION.as_c_fn()),
        first: Some(component::proposed::function::WEAPON_WALK_FIRST.as_c_fn()),
        next: Some(component::proposed::function::WEAPON_WALK_NEXT.as_c_fn()),
        release: image::address(s_mem::proposed::rva::SMEM_FREE).as_c_fn(),
        filter: operand(player::proposed::EJECT_EQUIPMENT_FILTER_LEA, 3, 7), // lea r8,[rip+d32]
        bomb_tag: operand(player::proposed::EJECT_BOMB_TAG_LOAD, 2, 6),      // mov ecx,[rip+d32]
        empty: operand(player::proposed::EJECT_EMPTY_MACRO_LOAD, 3, 7),      // mov rcx,[rip+d32]
        mask: operand(player::proposed::EJECT_WEAPON_MASK_LEA, 3, 7),        // lea r9,[rip+d32]
    });
}

/// The arming's zero of the kit's counters (C's pvehk_weapons, pvehk_equip_faults).
pub fn kit_counts_clear() {
    STATE.weapons.set(0);
    STATE.equip_faults.set(0);
}

/// The arming's zero of the wares' counters (C's psuit_lists, psuit_launchers, psuit_faults).
pub fn suit_counts_clear() {
    STATE.lists.set(0);
    STATE.launchers.set(0);
    STATE.suit_faults.set(0);
}

// ---- The weapon groups (suit_kit.rs) ----

/// The groups' functions are there.
pub fn can_install() -> bool {
    STATE.kit.get().install.is_some()
}

/// X4's weapon of the description's macro on `suit` into `out`, or none.
pub fn install_weapon(suit: Address, out: &mut Address, description: *mut u8) {
    if let Some(install) = STATE.kit.get().install {
        install(suit, out, description);
    }
}

/// The install description's end.
pub fn description_end(description: *mut u8) {
    if let Some(end) = STATE.kit.get().description_end {
        end(description);
    }
}

/// `weapon` into weapon group `group` of `suit`.
pub fn group(suit: Address, weapon: Address, group: c_uint, primary: u8) {
    if let Some(into) = STATE.kit.get().group {
        into(suit, weapon, group, primary);
    }
}

/// A ship macro's data.
pub fn macro_data(item: Address) -> Address {
    STATE.kit.get().macro_data.map_or(Address::NULL, |data| data(item))
}

/// The active group of `suit`.
pub fn activate(suit: Address, group: c_uint, primary: u8) {
    if let Some(activate) = STATE.kit.get().activate {
        activate(suit, group, primary);
    }
}

/// `n` more weapons grouped.
pub fn weapons_add(n: c_uint) {
    STATE.weapons.set(STATE.weapons.get().wrapping_add(u64::from(n)));
}

/// One more equip fault.
pub fn equip_fault() {
    STATE.equip_faults.bump();
}

// ---- The wares and the bombs (suit_wares.rs, suit_kit.rs, x4_needs.rs) ----

/// The fill and the equipment filter are there.
pub fn can_fill() -> bool {
    let suit = STATE.suit.get();
    suit.fill.is_some() && !suit.filter.is_null()
}

/// The eject's ware filter "tagged equipment".
pub fn equipment_filter() -> Address {
    STATE.suit.get().filter
}

/// A character macro's properties.
pub fn character(item: Address) -> Address {
    STATE.suit.get().character.map_or(Address::NULL, |character| character(item))
}

/// ...its spacesuit macro.
pub fn suit_macro(properties: Address) -> Address {
    STATE.suit.get().suit_macro.map_or(Address::NULL, |suit_macro| suit_macro(properties))
}

/// An inventory's wares through `filter` into `map`.
pub fn fill(inventory: Address, map: *mut SuitMap, filter: Address) {
    if let Some(fill) = STATE.suit.get().fill {
        fill(inventory, map, filter, 0);
    }
}

/// A macro's built-in connection macros ({begin, end}).
pub fn built_in(item: Address) -> Address {
    STATE.suit.get().built_in.map_or(Address::NULL, |built_in| built_in(item, 0))
}

/// The holder of the empty connection's macro.
pub fn empty_holder() -> Address {
    STATE.suit.get().empty
}

/// A component macro's properties.
pub fn properties(item: Address) -> Address {
    STATE.suit.get().component.map_or(Address::NULL, |component| component(item))
}

/// The release is there.
pub fn can_release() -> bool {
    STATE.suit.get().release.is_some()
}

/// A ware map's storage freed.
pub fn release_map(p: Address, bytes: usize, alignment: c_uint) {
    if let Some(release) = STATE.suit.get().release {
        release(p, bytes, alignment);
    }
}

/// One more list made.
pub fn list_ready() {
    STATE.lists.bump();
}

/// One more wares fault.
pub fn suit_fault() {
    STATE.suit_faults.bump();
}

/// The ammunition step is there.
pub fn can_load() -> bool {
    STATE.suit.get().ammo.is_some()
}

/// The eject's bomb tag id's address.
pub fn bomb_tag() -> Address {
    STATE.suit.get().bomb_tag
}

/// The filter of `tag`.
pub fn tag_filter(tag: u32) -> Address {
    STATE.suit.get().tag_filter.map_or(Address::NULL, |of_tag| of_tag(tag, 0))
}

/// The weapon walk's first child of `list` into `walk`, through the eject's mask.
pub fn first_child(walk: *mut u8, list: Address) {
    let suit = STATE.suit.get();
    if let Some(first) = suit.first {
        first(walk, list, Address::NULL, suit.mask);
    }
}

/// The weapon walk's next child.
pub fn next_child(walk: *mut u8) {
    if let Some(next) = STATE.suit.get().next {
        next(walk);
    }
}

/// A launcher's ammunition from `map`.
pub fn load_ammo(weapon: Address, map: *mut SuitMap, chosen: Address) {
    if let Some(ammo) = STATE.suit.get().ammo {
        ammo(weapon, map, chosen);
    }
}

/// `n` more launchers loaded.
pub fn launchers_add(n: c_uint) {
    STATE.launchers.set(STATE.launchers.get().wrapping_add(u64::from(n)));
}

// ---- The start and the watch (suit_launch.rs) ----

/// The start's four functions are there.
pub fn launch_ready() -> bool {
    let launch = STATE.launch.get();
    launch.place.is_some()
        && launch.velocity.is_some()
        && launch.linear.is_some()
        && launch.allocate.is_some()
}

/// The velocity reader is there.
pub fn have_velocity() -> bool {
    STATE.launch.get().velocity.is_some()
}

/// The eject's place and push of a suit leaving `ship`.
pub fn place_suit(ship: Address, pose: *mut f32, v: *mut f32, push: f32, zone: Address, now: f64) {
    if let Some(place) = STATE.launch.get().place {
        place(ship, pose, v, push, zone, now);
    }
}

/// X4's allocation of a movement controller's memory.
pub fn allocate_motion(size: usize, alignment: c_uint) -> Address {
    STATE.launch.get().allocate.map_or(Address::NULL, |allocate| allocate(size, 0, 0, 0, alignment))
}

/// A linear velocity controller made in `memory`.
pub fn linear(memory: Address, pose: *const f32, v: *const f32, now: f64) -> Address {
    STATE.launch.get().linear.map_or(Address::NULL, |linear| linear(memory, pose, v, now, 1))
}

/// A suit's velocity rows into `v`.
pub fn read_velocity(suit: Address, v: *mut f32, now: f64, zone: Address) {
    if let Some(velocity) = STATE.launch.get().velocity {
        velocity(suit, v, now, zone, 0, 1, Address::NULL);
    }
}

/// A start skipped, and why.
pub fn launch_skip(why: CText) {
    STATE.launch_why.set(why);
    STATE.launch_skips.bump();
}

/// The last start's velocity.
pub fn launch_velocity_set(v: [f32; 3]) {
    STATE.launch_velocity.set(v);
}

/// A start done.
pub fn launch_count() {
    STATE.launch_why.set(CText::of(c"-"));
    STATE.launches.bump();
}

/// The eject's later steps' functions are there.
pub fn exit_ready() -> bool {
    let exit = STATE.exit.get();
    exit.path_of.is_some()
        && exit.assist.is_some()
        && exit.reference.is_some()
        && exit.filter.is_some()
        && exit.first.is_some()
        && exit.admit.is_some()
        && exit.open.is_some()
        && !exit.hatch_class.is_null()
}

/// The suit's path as the eject leaves it: its mode, no flight assist, the ship left as its forced reference.
pub fn exit_path(suit: Address, ship_id: u64) {
    let exit = STATE.exit.get();
    let (Some(path_of), Some(assist), Some(reference)) = (exit.path_of, exit.assist, exit.reference) else {
        return;
    };
    let path = path_of(suit, 1);
    if !path.is_null() {
        x4_needs::path_mode(path);
    }
    assist(suit, 0);
    let path = path_of(suit, 1);
    if !path.is_null() {
        reference(path, ship_id);
    }
}

/// The ship's suit hatch (the eject's filter: its first child of the hatch class), NULL none.
pub fn find_hatch(ship: Address) -> Address {
    let exit = STATE.exit.get();
    let (Some(filter), Some(first)) = (exit.filter, exit.first) else {
        return Address::NULL;
    };
    let class = exit.hatch_class.as_c().cast::<u32>().cast_const();
    let chosen = filter(ship, class, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0);
    let mut hatch = Address::NULL;
    first(ship, &raw mut hatch, chosen);
    hatch
}

/// The hatch takes the suit and opens with its door animation.
pub fn open_hatch(hatch: Address, suit: Address) {
    let exit = STATE.exit.get();
    if let (Some(admit), Some(open)) = (exit.admit, exit.open) {
        admit(hatch, suit);
        open(hatch);
    }
}

/// Count `i` of the exits (0 steps given, 1 hatch opened, 2 no hatch).
pub fn exit_count(i: usize) {
    let mut exit = STATE.exit.get();
    exit.counts[i] = exit.counts[i].wrapping_add(1);
    STATE.exit.set(exit);
}

/// Watch row `i`: its suit, id and last tick.
pub fn watch_set(i: c_uint, suit: Address, id: u64, until: u64) {
    let row = STATE.watch.at(i as usize);
    STATE.watch.set_at(i as usize, WatchRow { suit, id, until, ..row });
}

/// Watch row `i`'s movement: none seen yet.
pub fn watch_initial(i: c_uint) {
    watch_changed(i, Address::new(1));
}

/// Watch row `i`.
pub fn watch(i: c_uint) -> WatchRow {
    STATE.watch.at(i as usize)
}

/// Watch row `i`'s movement as now seen.
pub fn watch_changed(i: c_uint, movement: Address) {
    let row = STATE.watch.at(i as usize);
    STATE.watch.set_at(i as usize, WatchRow { movement, ..row });
}

/// Watch row `i` ends.
pub fn watch_clear(i: c_uint) {
    STATE.watch.set_at(i as usize, WatchRow::NONE);
}
