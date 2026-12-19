//! X4 record layouts and live virtual calls used by the suit, and the X4 code pilot death pins.
use core::ffi::CStr;

use x4::data::{
    component, component_filter_by_template, container, linear_velocity_controller, suit_exit, weapon,
};
use x4::{Address, guard, image};

use super::{c_api, suit_state};

/// The eject's aligned install description, with four inline entries and one macro.
#[repr(align(16))]
pub struct Description([u8; 0x60]);

impl Description {
    /// The vtable in pilot native's image, selected before each macro read.
    pub fn vtable() -> Address {
        image::address_in(c_api::native_base(), component_filter_by_template::global::VTABLE.rva)
    }

    /// Initialise only the three fields X4's installer needs.
    pub fn new(vtable: Address, item: Address) -> Self {
        let mut bytes = [0; 0x60];
        let at = component_filter_by_template::proposed::MACRO;
        bytes[..8].copy_from_slice(&vtable.value().to_ne_bytes());
        bytes[0x28..0x30].copy_from_slice(&4u64.to_ne_bytes());
        bytes[at..at + 8].copy_from_slice(&item.value().to_ne_bytes());
        Self(bytes)
    }

    /// The installer and the destructor get the same record.
    pub fn pointer(&mut self) -> *mut u8 {
        self.0.as_mut_ptr()
    }
}

/// The vector of macros for one group occupies three words.
pub const fn group_size() -> usize {
    24
}

/// The ware map grows in blocks of four entries.
pub const fn map_alignment() -> usize {
    0x40
}

/// X4's component iterator, filled by first and advanced by next.
#[repr(align(16))]
pub struct Walk([u8; 0x28]);

impl Walk {
    /// The iterator starts cleared.
    pub fn new() -> Self {
        Self([0; 0x28])
    }

    /// The list starts one word into the children record.
    pub fn first(&mut self, children: Address) {
        suit_state::first_child(self.0.as_mut_ptr(), children.offset(8));
    }

    /// Move to the next child, including after an unreadable item.
    pub fn advance(&mut self) {
        suit_state::next_child(self.0.as_mut_ptr());
    }

    /// A null bucket ends the walk.
    pub fn bucket(&self) -> Address {
        Address::new(usize::from_ne_bytes(self.0[..8].try_into().expect("bucket")))
    }

    /// Index into the current bucket.
    pub fn index(&self) -> usize {
        u32::from_ne_bytes(self.0[0x10..0x14].try_into().expect("index")) as usize
    }
}

/// Raise the execute fault caught by the eject's guard on a missing live entry.
fn null_call() {
    guard::raise_with(0xc000_0005, 0, &[8, 0]);
}

/// The eject checks the real class (slot 572), distinct from the zone ancestry query.
pub fn launcher(item: Address) -> bool {
    let Some(table) = item.read::<Address>().filter(|p| !p.is_null()) else {
        return false;
    };
    let entry = table.offset(component::slot::IS_REAL_CLASS.offset()).load_plain::<Address>();
    let Some(check) = entry.as_c_fn::<extern "C" fn(Address, u32) -> u8>() else {
        null_call();
        return false;
    };
    check(item, weapon::proposed::CLASS_BOMB_LAUNCHER) != 0
}

/// Allocation size for the linear velocity controller.
pub const fn motion_size() -> usize {
    linear_velocity_controller::proposed::SIZE as usize
}

/// The controller setter on the suit's vtable (slot 829).
pub fn setter(table: Address) -> Address {
    table.offset(component::proposed::slot::SET_MOVEMENT_CONTROLLER.offset()).load_plain()
}

/// X4 may have changed the setter since the check before the launch.
pub fn set_motion(table: Address, suit: Address, controller: Address) {
    let Some(set) = setter(table).as_c_fn::<extern "C" fn(Address, Address, u8, u8)>() else {
        null_call();
        return;
    };
    set(suit, controller, 1, 0);
}

/// The eject's call on the suit's new path (its vtable slot with the mode), right after the controller.
pub fn path_mode(path: Address) {
    let Some(table) = path.read::<Address>().filter(|p| !p.is_null()) else {
        return;
    };
    let entry = table.offset(suit_exit::proposed::PATH_MODE_SLOT as usize * 8).load_plain::<Address>();
    let Some(call) = entry.as_c_fn::<extern "C" fn(Address, u32)>() else {
        null_call();
        return;
    };
    call(path, suit_exit::proposed::PATH_MODE);
}

/// A ship without a suit hatch: its own entry time raised to `until` (Container slot 1103), as the eject does.
pub fn raise_entry_time(ship: Address, until: f64) {
    let Some(table) = ship.read::<Address>().filter(|p| !p.is_null()) else {
        return;
    };
    let entry =
        table.offset(container::slot::RAISE_OWN_ENTRY_TIME_TO_AT_LEAST.offset()).load_plain::<Address>();
    let Some(raise) = entry.as_c_fn::<extern "C" fn(Address, f64)>() else {
        null_call();
        return;
    };
    raise(ship, until);
}

/// The ship left and the time on the suit, when its body word is set (the eject's last step).
pub fn note_left(suit: Address, ship_id: u64, now: f64) {
    if suit.offset(suit_exit::proposed::SUIT_BODY as usize).read::<u64>().is_some_and(|body| body != 0) {
        suit.offset(suit_exit::proposed::SUIT_LEFT_SHIP as usize).store_plain(ship_id);
        suit.offset(suit_exit::proposed::SUIT_LEFT_TIME as usize).store_plain(now);
    }
}

/// An in-image movement vtable in the original build's numbering.
pub fn movement_rva(table: Address) -> Option<u32> {
    let base = image::base() as usize;
    if base == 0 || table.value() <= base {
        return None;
    }
    let rva = image::rva900_of(table);
    (rva < 0x0800_0000).then_some(rva as u32)
}

/// The cue event's first value after its header is the event object.
pub fn cue_object(event: Address) -> Address {
    event.offset(8)
}

/// The suited entry asks IsClass for a container, with a signed class argument.
pub fn is_container(at: Address, table: Address) -> bool {
    let entry = table.offset(component::slot::IS_CLASS.offset()).load_plain::<Address>();
    let Some(test) = entry.as_c_fn::<extern "C" fn(Address, i32) -> u8>() else {
        null_call();
        return false;
    };
    test(at, component::proposed::CLASS_CONTAINER as i32) != 0
}

/// A player's carrier uses the unsigned form of the same class query.
pub fn is_object(at: Address, table: Address) -> bool {
    let entry = table.offset(component::slot::IS_CLASS.offset()).load_plain::<Address>();
    let Some(test) = entry.as_c_fn::<extern "C" fn(Address, u32) -> u8>() else {
        null_call();
        return false;
    };
    test(at, x4::data::class_id::proposed::OBJECT) != 0
}

/// Ask the event's type slot inside the forwarding fault boundary.
pub fn event_type(table: Address, event: Address) -> u32 {
    let at = table.offset(x4::data::event::slot::TYPE.offset()).load_plain::<Address>();
    let Some(get) = at.as_c_fn::<extern "C" fn(Address) -> u32>() else {
        null_call();
        return 0;
    };
    get(event)
}

/// Reload the listener method for each form of a forwarded event.
pub fn notify(table: Address, cue: Address, source: Address, now: f64, kind: u32, event: Address) {
    let slot = x4::data::md_cue::proposed::slot::LISTENER_ON_EVENT_VSLOT;
    let at = table.offset(slot.offset()).load_plain::<Address>();
    let Some(call) = at.as_c_fn::<extern "C" fn(Address, Address, f64, u32, Address)>() else {
        null_call();
        return;
    };
    call(cue, source, now, kind, event);
}

/// At the repaired notice's call site the actor is in RBX. Move it to R9 for the hook.
pub const fn repair_actor() -> [u8; 3] {
    [0x49, 0x89, 0xd9]
}

/// The hull must be strictly inside this distance from zero.
pub const fn hull_epsilon() -> f64 {
    1.0e-7
}

/// The old suit is removed by the component's Kill method with no attacker.
pub fn remove_suit(suit: Address, table: Address, now: f64) {
    let entry = table.offset(component::slot::KILL.offset()).load_plain::<Address>();
    let Some(kill) = entry.as_c_fn::<extern "C" fn(Address, u32, Address, f64)>() else {
        null_call();
        return;
    };
    kill(suit, component::proposed::KILL_METHOD_REMOVED, Address::NULL, now);
}

/// The parent walk uses IsClass with a signed class argument.
pub fn is_ship(at: Address, table: Address) -> bool {
    let entry = table.offset(component::slot::IS_CLASS.offset()).load_plain::<Address>();
    let Some(test) = entry.as_c_fn::<extern "C" fn(Address, i32) -> u8>() else {
        null_call();
        return false;
    };
    test(at, component::proposed::CLASS_SHIP as i32) != 0
}

/// X4 removes the suit after its controller has been released and the player has left it.
pub fn remove_airlock_suit(suit: Address, table: Address, now: f64) {
    let entry = table.offset(component::slot::KILL.offset()).load_plain::<Address>();
    let Some(kill) = entry.as_c_fn::<extern "C" fn(Address, u32, Address, f64)>() else {
        null_call();
        return;
    };
    kill(suit, component::proposed::KILL_METHOD_REMOVED, Address::NULL, now);
}

/// The eject's ware filter's test of a ware: its vtable slot (the fourth).
pub const fn filter_test_slot() -> usize {
    3
}

/// One pinned range of X4's code: its 9.00 RVA, its length and its SHA-256 (hex).
pub struct Pin(pub u32, pub u32, pub &'static CStr);

/// X4's code pilot death relies on, each range hashed at the arming (C's pdeath_pin_table), in C's order.
pub static PINS: [Pin; 37] = [
    // the hull at zero
    Pin(0x518210, 1396, c"521c1f3b8aee2f13c5ca701477cc2c8c7061ed928f17bb9774072cdf28734906"),
    // eject active
    Pin(0x710a90, 60, c"a45746776fb1d406eab65098063421f2423e9c6be634f6320f876859515db7ba"),
    // the eject
    Pin(0x70efd0, 5055, c"00ae115c9190fe969bdaa82d59007880d8281133f9a0e05d2596c4fb728b9bff"),
    // the player killed
    Pin(0x7046e0, 1343, c"454f24948e328debb1f721c1bfa1ec978d99da02994af76a488c472680845c76"),
    // the game over
    Pin(0x5c3660, 1726, c"72630dcf8622f42576b5979a635ebfde6f52e2653961ea310e942d9975d192f9"),
    // the teleport event
    Pin(0x7052f0, 1965, c"c1344ac923adb1aca9fcf4ef5ed44173145a42631183992a873e131a6d61443c"),
    // the teleport
    Pin(0x7154b0, 4538, c"7f5210c56c082b9baf59be35b6d58c1f4072ee18a3ddcd57ffdd0bea9d77d9ce"),
    // a ship's weapon of a macro
    Pin(0x4d08a0, 0x23d, c"73bec8bb05e85b2b1b8b883d2f8be28c9c537b0cd562dc2caa7ab0497b533382"),
    // into its weapon group
    Pin(0x4e54c0, 0x37, c"2083f135f1e033fe41391afdd048b628ea732a6add082fc7cdc9346b71c6651b"),
    // the active group
    Pin(0x4e4a70, 0x2d, c"0ba1635085785d8ec7ed4cf3f1aa4dd81b546856c166d0880d5b630378330125"),
    // the ship macro's data (its group counts)
    Pin(0x59bdb0, 0xbb, c"e263a08b00707549efe1aba1f6b740af0eadfb7bf15096b5fc36bc0a2dd2702e"),
    // the install description's end
    Pin(0x11ded0, 0x1e, c"cc74f421cb491db7782bd543d0c3555c2d6fc2a8e739ebd1d1463ac642ccbc71"),
    // a character macro's properties
    Pin(0x7ab730, 0xc1, c"8bb1a0ad14efe33d17db98791b5ad8e5d425209dd75dd017cb492f589da6f89f"),
    // ...its spacesuit macro
    Pin(0x55fb00, 0x65, c"70a76fc945eb7e23271cabdb4f0f6653044a7117b8616e8a0387d19caedee719"),
    // a macro's built-in connection macros
    Pin(0xa2c820, 0x1c5, c"d3716c7f8a274e10c99b45f8bb851be6fd68d90a9ec979793e86c815f263c260"),
    // a component macro's properties
    Pin(0x490430, 0xc1, c"e0dab5c898d9ace2b75a829394bc06caf41eac9f2b617b4c12045fcfb6dee462"),
    // an inventory's wares through a filter
    Pin(0x8eff70, 0x258, c"2e7f3cbc01bc9a00ff86c9b0250e74189634e5410c9f119a27987e6951636612"),
    // ...the filter "tagged equipment"
    Pin(0x8ee5b0, 0x13, c"318fefcfbaa7a07dbaecb2d1ab7a0cd1a2ab6dd55a51434fdff3705f0eeee11d"),
    // ...the filter of a tag (cached)
    Pin(0x8ee1d0, 0xa5, c"62a650afd093656c3caea9aea805de7eb5e0e97d9e7083b2338062ec2f0e625b"),
    // a launcher's ammunition from a ware map
    Pin(0x81e0d0, 0x19d, c"36815c9b0e6e94354f50f7c3ef6491e15a0e638a1cca4c8eed57da018b584962"),
    // a component's weapons: the first
    Pin(0x5b2450, 0x1c1, c"db3f72bd902e04586542892f40cd6b87d50c4d4aafa11ee29492d16d8b4677da"),
    // ...the next
    Pin(0x126410, 0x111, c"60be61bd30d4256624467d9a376e5f00f148992390212224392d9a2bc8f13edc"),
    // a ware map's storage freed (SMem)
    Pin(0x174f74c, 8, c"4b4906e2929003be6ee4555ff07aa4fb6311a2323b7355e0650563bb6c3bc7d8"),
    // the eject's place and push
    Pin(0x4e7e50, 0x10d, c"e48eca9fe3c28e54c564c75265df0309286401c9030b255023bc766422124006"),
    // ...its pose (GetTransformRelativeTo)
    Pin(0x3db8a0, 0x465, c"6e28847e1ab6eb2e206ec564645b32dee94a0fdd2eefe0884bdedad46da1ad90"),
    // ...or its pose and velocity
    Pin(0x3dc690, 0xa48, c"325cf23e8c8c6233175773f2acc8c24b8515e0e479cdecab41fe3e9f34e3eaae"),
    // a component's velocity (the rows)
    Pin(0x3dc040, 0x643, c"d0455a15969addc25f201703da416f281cedc7c2d44fa9737ab1cb20037e7be8"),
    // SMem::Allocate
    Pin(0x14b7140, 0x160, c"2f92bf1bda4f4f9e7bfa7bdd22e5f146ef38f9bca8caa7cabfba71a89939e38e"),
    // U::LinearVelocityController's constructor
    Pin(0xe23440, 0xd1, c"cf11e81a5bf496f1284f98c9b34a8245df44a27e304640186309244cc0d2dcf0"),
    // the suit's slot 829 (its setter)
    Pin(0x6cd8b0, 0x27, c"9317be9e33cdf30695ab01f4dfb062d85b836a872a3019c103cf9279c4ff2a32"),
    // the eject's later steps: an object's path
    Pin(0x6e0160, 0x1a4, c"9b441ecf2bc85e16441f507cb8fed2de86b36a7a7fe3e9132c81ad224f281471"),
    // ...its flight assist order
    Pin(0x6e1ac0, 0x75, c"593df90ff1c393c4b455fa4cad8f2fdf27248620afdbaf798eac91ed45e7c4b4"),
    // ...a path's forced reference order
    Pin(0xea3b70, 0x6f, c"2a0e2ad42e0f4db66820c7c0e24b39147ebf585295a0987eeca5eda6ad4452fd"),
    // ...the hatch's child filter
    Pin(0x417160, 0x184, c"a1a6c7785213ab0edba3d20c5404478ff008ed8b3946c2f8a4c4d713af1fdcaf"),
    // ...the first child through it
    Pin(0x3f6ec0, 0x184, c"448e99ed0d8105268365c607067145dad6f8aeb5afa5dc50cb17c59b55630995"),
    // ...the hatch takes the suit
    Pin(0x53d530, 0x551, c"ad34fed9164b9f6b3ee7382cc739ed754b1c976846829087c960c662cae5fccf"),
    // ...the hatch opens with its door animation
    Pin(0x53e2f0, 0x106, c"62250a393dcee1e74299c16230dd512b0112fd37a250a439a66ca079bf879bd1"),
];

/// U::PlayerOwnedObjectAttackedObjectEvent's vtable: MD's handler takes the player's answer from any source.
pub const FWD_ANSWER_EVENT: u32 = 0x2ba90e8;
