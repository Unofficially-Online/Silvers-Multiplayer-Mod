//! X4 fields and controller identities used when a pilot slot resolves its saved ship.
use x4::data::{component, controller, dock_movement_controller, highway_ship_controller};
use x4::data::{navigation_agent, navigation_controller, positional, undock_movement_controller};
use x4::{Address, image};

use super::c_api;

/// Vtable of the temporary docking controller.
pub const DOCK: u32 = dock_movement_controller::global::VTABLE.rva;
/// Vtable of the temporary undocking controller.
pub const UNDOCK: u32 = undock_movement_controller::global::VTABLE.rva;
/// Vtable of the highway controller.
pub const HIGHWAY: u32 = highway_ship_controller::global::VTABLE_2C3F090.rva;

/// Check the registry answer before walking its controller chain.
pub fn runtime(object: Address) -> Option<u64> {
    object.offset(component::RUNTIME_ID.offset).read()
}

/// Preserve the controller word even on a failed guarded read for the later stock fallback.
pub fn read_controller(object: Address, controller: &mut Address) -> bool {
    c_api::read_pointer(object.offset(positional::MOVEMENT_CONTROLLER), controller)
}

/// A controller must point back to its ship.
pub fn controller_object(at: Address) -> Option<Address> {
    at.offset(controller::OBJECT).read()
}

/// The pathing agent on the controller, when present.
pub fn agent(at: Address) -> Option<Address> {
    at.offset(navigation_controller::AGENT).read::<Address>().filter(|a| !a.is_null())
}

/// The agent must name the very same ship.
pub fn agent_object(at: Address) -> Option<Address> {
    at.offset(navigation_agent::COMPONENT).read()
}

/// A readable null solver is a valid resolution without driving.
pub fn solver(at: Address) -> Option<Address> {
    at.offset(navigation_agent::proposed::MOTION_SOLVER).read()
}

/// A stock slot can temporarily have a docking or highway controller instead of a flight chain.
pub fn temporary_controller(at: Address) -> Option<&'static core::ffi::CStr> {
    let mut vtable = Address::NULL;
    if c_api::read_pointer(at, &mut vtable)
        && (vtable == image::address(DOCK) || vtable == image::address(UNDOCK))
    {
        Some(c"docking")
    } else if vtable == image::address(HIGHWAY) {
        Some(c"highway")
    } else {
        None
    }
}

use x4::data::{game, game_class, motion_solver, player_controller, universe_id, universe_id_map};

/// Flight agent offset of the eight motion limits.
pub const LIMITS: usize = x4::data::agent::proposed::FLIGHT_LIMITS;

/// Identify the solver by the position of the angular or linear request object within it.
pub fn request_solver(request: Address, group: u32) -> Address {
    let offset = if group == 0 {
        motion_solver::proposed::ANGULAR_CONTROLLER
    } else {
        motion_solver::proposed::LINEAR_CONTROLLER
    };
    Address::new(request.value().wrapping_sub(offset))
}

/// The clamp's eight words must be fetched by one guarded read.
pub fn limits(agent: Address) -> Option<[f32; 8]> {
    agent.offset(LIMITS).read()
}

/// Validate the controller accessor before calling it, then check the returned vtable.
pub fn player_controller() -> Address {
    if !super::entry_install::capture_pins() {
        return Address::NULL;
    }
    let get = game::proposed::function::PLAYER_CONTROLLER.as_c_fn::<extern "C" fn(Address) -> Address>();
    let controller = get(image::address(game_class::global::INSTANCE.rva));
    if !controller.is_null()
        && controller.read::<Address>() == Some(image::address(player_controller::global::VTABLE.rva))
    {
        controller
    } else {
        Address::NULL
    }
}

/// Resolve the image arguments before the pass checks whether piloting is armed.
pub fn pass() -> c_api::Pass {
    let controller = player_controller();
    let player = if controller.is_null() {
        Address::NULL
    } else {
        controller_object(controller).unwrap_or(Address::NULL)
    };
    c_api::Pass::from_image(
        universe_id_map::function::FIND.entry(),
        image::load_global(&universe_id::global::MAP),
        player,
        controller,
        player_controller::proposed::function::REFRESH_CONTEXTS.entry(),
        player_controller::proposed::function::AGENT_HAS_AUTHORITY.entry(),
        image::address(player_controller::global::CONTROLS_DEACTIVATION_COUNT.rva),
        image::address(player_controller::global::INPUT_CONTEXTS_REQUESTED.rva),
        image::address(player_controller::global::INPUT_FLIGHT_CONTROL.rva),
    )
}

use x4::data::{input, player, velocity_controller};

/// Offset of the copied request entry on the thunk page.
pub const TRAMPOLINE: u32 = 2496;
/// Offset of the request dispatcher on the thunk page.
pub const DISPATCH: u32 = 2528;
/// The pinned velocity request entry.
pub const REQUEST: u32 = velocity_controller::function::REQUEST.rva;

/// The same velocity entry monitored by request_entry.
pub fn request_entry() -> Address {
    image::address(REQUEST)
}

/// The lookup pin covers the complete registry function.
pub fn registry_matches() -> bool {
    x4::pin_ok(&universe_id_map::function::FIND)
}

/// Verify controller, channel, assist, boost and travel in that order.
pub fn capture_matches() -> bool {
    x4::pin_ok(&game::proposed::pin::PLAYER_CONTROLLER_WHOLE)
        && c_api::hash_range(
            player_controller::proposed::function::INPUT_CHANNEL.entry(),
            4712,
            c"2a2145135a34b685e82fdc774c6e1b255f4e99c3b72ad26eac3a8961bbfaf487",
        )
        && c_api::hash_range(
            player::proposed::function::IS_FLIGHT_ASSIST_ACTIVE.entry(),
            91,
            c"46f11b7670b45cff7e4f4e96e0087afa3afb93d491622160803a99bddc7469d3",
        )
        && c_api::hash_range(
            player_controller::proposed::function::IS_BOOSTING.entry(),
            77,
            c"929dedb5c752070cacf8e090a08a8c963e34ed124129184e1951e86d20960fa3",
        )
        && c_api::hash_range(
            player_controller::proposed::function::IS_TRAVELLING.entry(),
            56,
            c"d19a760d39407a1e7831ddffddd40702bb2e6ce23ab5d6ba7b6b8173a03f9c3e",
        )
}

/// Preserve both refresh checks, first the body alone and then the range with its removal tail.
pub fn suppression_matches() -> bool {
    c_api::hash_range(
        player::proposed::function::DEACTIVATE_CONTROLS.entry(),
        54,
        c"ec618b3d0aa0db0021012ccc43509c3f6c7d0cbaa234f506d7a7b0c08bd474c7",
    ) && c_api::hash_range(
        player::proposed::function::ACTIVATE_CONTROLS.entry(),
        66,
        c"712e88aa8e43cf4271c06f866dd64b6a0c2fbf938852efa14138ecc78fc9455e",
    ) && c_api::hash_range(
        player_controller::proposed::function::REFRESH_CONTEXTS.entry(),
        53,
        c"71e1d4718f219b147fe6dc46d86dd4e34956b0305aa07babd05f2a6a5c59a91c",
    ) && c_api::hash_range(
        player_controller::proposed::function::REFRESH_CONTEXTS.entry(),
        137,
        c"2f09f72542b0e0526df12d2df393b4c5fb2a2a909ac4539162a8125417f6ee27",
    ) && c_api::hash_range(
        player_controller::proposed::function::REQUEST_CONTEXTS.entry(),
        493,
        c"01165eddbdd9bfe5cb36d6fc1ce4c84f5f59012df7f92dfd00fe813ff26482f1",
    ) && x4::pin_ok(&input::proposed::function::WITHDRAW_CONTEXT)
        && x4::pin_ok(&player_controller::proposed::pin::AGENT_HAS_AUTHORITY_WHOLE)
}

/// The restore needs only the refresh callback, the deactivation count and the stored presence.
pub fn release_controls() -> super::controls_apply::Controls {
    super::controls_apply::Controls {
        counter: image::address(player_controller::global::CONTROLS_DEACTIVATION_COUNT.rva),
        contexts: Address::NULL,
        refresh: player_controller::proposed::function::REFRESH_CONTEXTS.entry().as_c_fn(),
        present: c_api::controls_present.get(),
    }
}

use x4::data::{player_input, thread_state};

/// A target pointer in the manager and a runtime ID on that target.
pub fn soft_target() -> Option<u64> {
    let manager = image::read_global::<Address>(&player::global::SOFT_TARGET_MANAGER)?;
    if manager.is_null() {
        return None;
    }
    let target = manager.offset(0x40).read::<Address>()?;
    if target.is_null() {
        return None;
    }
    target.offset(0x50).read::<u64>().filter(|&id| id != 0)
}

/// Processed control channels run from strafe through roll.
pub fn input_channel(controller: Address, index: u32) -> f32 {
    let read =
        player_controller::proposed::function::INPUT_CHANNEL.as_c_fn::<extern "C" fn(Address, u32) -> f32>();
    read(controller, player_controller::proposed::INPUT_CHANNEL_STRAFE_X + index)
}

/// The stock throttle setpoint is read separately from the channels.
pub fn throttle() -> Option<f32> {
    image::read_global(&player_input::global::THROTTLE_DESIRED)
}

/// Use the slot array saved before the channel calls. Sample time only from an initialized block.
pub fn time_at(slots: Address) -> Option<f64> {
    if slots.is_null() {
        return None;
    }
    let block = slots.load_plain::<Address>();
    if block.is_null() || block.offset(thread_state::INITIALIZED).load_plain::<u8>() == 0 {
        return None;
    }
    Some(block.offset(thread_state::GAME_TIME).load_plain())
}

/// The capture pins cover each of the three mode predicates.
pub fn assisted() -> bool {
    let check = player::proposed::function::IS_FLIGHT_ASSIST_ACTIVE.as_c_fn::<extern "C" fn() -> u8>();
    check() != 0
}

/// Boost depends on the thread's current game time.
pub fn boosting(controller: Address, time: f64) -> bool {
    let check =
        player_controller::proposed::function::IS_BOOSTING.as_c_fn::<extern "C" fn(Address, f64) -> u8>();
    check(controller, time) != 0
}

/// Travel is checked after boost.
pub fn travelling(controller: Address) -> bool {
    let check =
        player_controller::proposed::function::IS_TRAVELLING.as_c_fn::<extern "C" fn(Address) -> u8>();
    check(controller) != 0
}

/// The four trigger flags are one guarded read.
pub fn triggers() -> Option<[u8; 4]> {
    image::read_global(&player::global::TRIGGERS)
}

use x4::data::{input_mapping, universe};

/// Entry that stops an existing magnet sound.
pub const SET_MAGNET: u32 = player::proposed::function::SET_LOOT_MAGNET.rva;
/// Player byte indicating an active magnet.
pub const MAGNET_FLAG: usize = player::LOOT_MAGNET;
/// Player field indicating a running loop sound.
pub const MAGNET_SOUND: usize = player::LOOT_MAGNET_SOUND;
/// Input state handler that accepts the magnet key.
pub const MAGNET_HANDLER: u32 = player::proposed::function::INPUT_STATE_HANDLER.rva;
/// Input mapping key for the container magnet.
pub const MAGNET_STATE: u32 = input_mapping::proposed::STATE_LOOTMAGNET;
/// Setter call in the state handler.
pub const MAGNET_SET_CALL: u32 = player::proposed::INPUT_STATE_HANDLER_SET_MAGNET_CALL;
/// Beginning of the six verified bytes preceding the setter call.
pub const MAGNET_CASE: u32 = MAGNET_SET_CALL - 6;
/// Feedback call in the same state handler.
pub const MAGNET_FEEDBACK_CALL: u32 = player::proposed::INPUT_STATE_HANDLER_FEEDBACK_CALL;
/// Entry for notifying the input manager.
pub const FEEDBACK: u32 = input::proposed::function::FEEDBACK.rva;
/// Global holding the feedback manager.
pub const MANAGER: u32 = input::global::FEEDBACK_MANAGER.rva;
/// Global holding the active universe.
pub const UNIVERSE: u32 = universe::global::INSTANCE.rva;
/// Offset of the current scoped player in the universe.
pub const SINGLETON: usize = universe::PLAYER.offset;

/// Resolve a near call in the native image supplied by the pilot pass.
pub fn magnet_target(site: u32) -> u32 {
    let at = image::address_in(c_api::native_base(), site);
    let Some([0xe8, a, b, c, d]) = at.read::<[u8; 5]>() else {
        return 0;
    };
    image::rel(site.wrapping_add(5), i32::from_le_bytes([a, b, c, d]))
}

/// The report checks the setter independently of the cached replay decision.
pub fn setter_matches() -> bool {
    let base = c_api::native_base();
    !base.is_null() && image::address_in(base, SET_MAGNET).read::<[u8; 18]>() == Some(c_api::setter_head())
}

/// Verify the handler branch and both calls after verifying the setter.
pub fn magnet_matches() -> bool {
    setter_matches()
        && image::address_in(c_api::native_base(), MAGNET_CASE).read::<[u8; 6]>() == Some(c_api::case_head())
        && magnet_target(MAGNET_SET_CALL) == SET_MAGNET
        && magnet_target(MAGNET_FEEDBACK_CALL) == FEEDBACK
}

/// Only a key dispatched to the actual input state handler can be intercepted.
pub fn magnet_handler(handler: Address) -> bool {
    let base = c_api::native_base();
    !base.is_null() && image::address_in(base, MAGNET_HANDLER) == handler
}

/// The active player is the singleton that the stock replay scope selected.
pub fn scoped_player() -> Option<Address> {
    let at = image::address_in(c_api::native_base(), UNIVERSE);
    let universe = at.read::<Address>().filter(|p| !p.is_null())?;
    universe.offset(SINGLETON).read::<Address>().filter(|p| !p.is_null())
}

/// Read the flag before looking for the loop sound.
pub fn magnet_status(player: Address) -> Option<(u8, bool)> {
    if player.is_null() {
        return None;
    }
    let flag = player.offset(MAGNET_FLAG).read::<u8>()?;
    let sound = player.offset(MAGNET_SOUND).read::<u32>()?;
    Some((flag, sound != 0))
}

/// Stop an existing hum through the game and keep all other remote changes silent.
pub fn magnet_set(player: Address, value: u8) {
    if value == 0 && player.offset(MAGNET_SOUND).read::<u32>().is_some_and(|hum| hum != 0) {
        let setter = image::address_in(c_api::native_base(), SET_MAGNET);
        let stop = setter.as_c_fn::<extern "C" fn(Address, u8)>().expect("magnet setter");
        stop(player, 0);
    } else {
        player.offset(MAGNET_FLAG).store_plain(value);
    }
}

/// Resolve feedback only after the player update and only without a test callback.
pub fn magnet_feedback(enabled: bool) {
    let state =
        if enabled { input::proposed::FEEDBACK_STATE_ON } else { input::proposed::FEEDBACK_STATE_OFF };
    if c_api::has_feedback_test() != 0 {
        c_api::feedback_test(state as i32);
        return;
    }
    let at = image::address_in(c_api::native_base(), MANAGER);
    if let Some(manager) = at.read::<Address>().filter(|p| !p.is_null()) {
        type Feedback = extern "C" fn(Address, i32, i32, i32, Address, f32);
        let call = image::address_in(c_api::native_base(), FEEDBACK);
        let notify = call.as_c_fn::<Feedback>().expect("magnet feedback");
        let kind = input::proposed::FEEDBACK_KIND_MAGNET;
        notify(manager, MAGNET_STATE as i32, state as i32, kind as i32, Address::NULL, 0.0);
    }
}
