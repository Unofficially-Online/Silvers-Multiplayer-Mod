//! Image checks, field reads and table entries used by the Windows sampler.
use x4::data::{
    component, component_registry, destructible, faction, frame, frame_tick, r#macro, main_message_loop,
    navigation_controller as nav, object, pathing_state, positional, save_import, ship_small, std_string,
    timer, timer_base, universe_id, universe_id_map, vbi_table,
};
use x4::{Address, image, mem, pin_ok};

use super::c_api::Finder;
use super::types::{Bank, Hold, NAME_SIZE};

/// The fixed-step patch replaces the conditional branch with a two-byte nop.
const FIXED_BRANCH: u16 = 0x9066;
/// Original branch for the hash of the local copy.
const ORIGINAL_BRANCH: u16 = 0x0874;

/// Word of the main loop that dispatches FrameTick.
pub fn main_word() -> Address {
    image::address(main_message_loop::proposed::site::FRAME_TICK_CALL_12AE9D0.rva)
}

/// First word of the identity import routine.
pub fn import_word() -> Address {
    image::address(save_import::proposed::function::COMPONENT_ID.rva)
}

/// Require the installed branch, the exact timestep and a clear movie capture flag.
pub fn fixed_step(expected: u64) -> bool {
    use frame_tick::global::{MOVIE_CAPTURE_ACTIVE, MOVIE_CAPTURE_FRAME_TIME};
    image::address(frame::proposed::TICK_DT_PATCH_SITE).read() == Some(FIXED_BRANCH)
        && image::address(MOVIE_CAPTURE_FRAME_TIME.rva).read() == Some(expected)
        && image::address(MOVIE_CAPTURE_ACTIVE.rva).read::<u8>() == Some(0)
}

/// Undo the fixed-step branch in a private copy only, then check both code hashes in order.
pub fn clock_code() -> bool {
    use frame_tick::proposed::function::FRAME_TICK;
    let mut tick = [0; FRAME_TICK.size as usize];
    if !image::address(FRAME_TICK.rva).read_into(&mut tick) {
        return false;
    }
    super::c_api::unpatch_tick(tick.as_mut_ptr(), tick.len());
    let offset = (frame::proposed::TICK_DT_PATCH_SITE - FRAME_TICK.rva) as usize;
    let branch = &mut tick[offset..offset + 2];
    if branch != FIXED_BRANCH.to_ne_bytes() {
        return false;
    }
    branch.copy_from_slice(&ORIGINAL_BRANCH.to_ne_bytes());
    mem::hash_ok(&tick, FRAME_TICK.sha()) && pin_ok(&timer_base::proposed::function::GET_UNPAUSED_REAL_TIME)
}

/// Check the registry prefix, transform getter and implementation before claiming a contract.
pub fn actor_code() -> bool {
    pin_ok(&component_registry::proposed::pin::FIND_20)
        && pin_ok(&nav::function::GET_TRANSFORM)
        && pin_ok(&nav::function::GET_TRANSFORM_IMPL)
}

/// Keep each successful read and any bytes of a partially failed read in the caller's guard.
pub fn clocks(hold: &mut Hold) -> bool {
    use timer::global::{GAME_TIME, REAL_TIME};
    use timer_base::global::{SPEED, UNPAUSED_REAL_TIME};
    let table = image::address(vbi_table::global::INSTANCE.rva);
    mem::read_into(table.as_c(), &mut hold.table)
        && hold.table != 0
        && mem::read_into(
            Address::new(hold.table).offset(vbi_table::proposed::LOADING).as_c(),
            &mut hold.loading,
        )
        && hold.loading == 0
        && mem::read_into(image::address(SPEED.rva).as_c(), &mut hold.speed)
        && hold.speed == 1.0_f64.to_bits()
        && mem::read_into(image::address(GAME_TIME.rva).as_c(), &mut hold.game)
        && mem::read_into(image::address(REAL_TIME.rva).as_c(), &mut hold.real)
        && mem::read_into(image::address(UNPAUSED_REAL_TIME.rva).as_c(), &mut hold.unpaused)
}

/// Obtain a fresh map before the first hold read of each sample.
pub fn registry() -> Option<Finder> {
    let map = image::address(universe_id::global::MAP.rva).read::<Address>()?;
    let entry = image::address(component_registry::proposed::pin::FIND_20.rva);
    (!map.is_null()).then(|| Finder::live(entry, map))
}

/// The registry must find a component for each nonzero reference.
pub fn lookup(finder: Finder, runtime: u64) -> Address {
    finder.find(runtime, universe_id_map::proposed::FIND_COMPONENT_FLAG)
}

/// The runtime word is checked independently of the map.
pub fn runtime(ship: Address) -> Option<u64> {
    ship.offset(component::RUNTIME_ID.offset).read()
}

/// A missing pointer fails the read before the next access.
fn link(at: Address) -> Option<Address> {
    at.read::<Address>().filter(|address| !address.is_null())
}

/// Read a short or heap-backed MSVC string and check its complete terminated identifier.
fn identifier(storage: Address, out: &mut [u8; NAME_SIZE]) -> Option<()> {
    if storage.is_null() {
        return None;
    }
    let length = storage.offset(std_string::SIZE).read::<usize>()?;
    if !(1..NAME_SIZE).contains(&length) {
        return None;
    }
    let capacity = storage.offset(std_string::CAPACITY).read::<usize>()?;
    if capacity < length {
        return None;
    }
    let data =
        if capacity >= std_string::proposed::INLINE_CAPACITY_10 as usize { link(storage)? } else { storage };
    if !data.read_into(&mut out[..=length]) || out[length] != 0 {
        return None;
    }
    (out[0].is_ascii_lowercase()
        && out[1..length].iter().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || *c == b'_'))
    .then_some(())
}

/// Check both tables and the macro name getter (slot 18) before reading the name.
pub fn macro_name(ship: Address, out: &mut [u8; NAME_SIZE]) -> Option<()> {
    if ship.read::<Address>()? != image::address(ship_small::global::VTABLE.rva) {
        return None;
    }
    let definition = link(ship.offset(component::MACRO))?;
    let table = definition.read::<Address>()?;
    if table != image::address(r#macro::global::VTABLE.rva)
        || table.offset(r#macro::slot::NAME.offset()).read::<Address>()?
            != image::address(r#macro::proposed::rva::NAME_GETTER)
    {
        return None;
    }
    identifier(definition.offset(r#macro::NAME), out)
}

/// Read the table again to check the true-owner getter (slot 708).
pub fn true_owner(ship: Address, out: &mut [u8; NAME_SIZE]) -> Option<()> {
    let table = ship.read::<Address>()?;
    if table.offset(component::slot::OWNER.offset()).read::<Address>()?
        != image::address(object::proposed::rva::GET_TRUE_OWNER_352B10)
    {
        return None;
    }
    let owner = link(ship.offset(object::TRUE_OWNER))?;
    identifier(owner.offset(faction::proposed::ID), out)
}

/// A successfully read null parent is allowed.
pub fn parent(ship: Address) -> Option<Address> {
    ship.offset(component::PARENT.offset).read()
}

/// Keep the hull bits even when the subsequent range check fails.
pub fn hull(ship: Address, out: &mut u64) -> bool {
    mem::read_into(ship.offset(destructible::HULL).as_c(), out)
}

/// Verify the navigation transform getter (slot 6) and the controller and agent back-pointers.
pub fn slots(ship: Address) -> Option<Address> {
    let controller = link(ship.offset(positional::MOVEMENT_CONTROLLER))?;
    let table = controller.read::<Address>()?;
    if table != image::address(nav::global::VTABLE.rva)
        || table.offset(nav::slot::GET_TRANSFORM.offset()).read::<Address>()?
            != image::address(nav::function::GET_TRANSFORM.rva)
        || controller.offset(nav::OWNER).read::<Address>()? != ship
    {
        return None;
    }
    let slots = link(controller.offset(nav::STATE_SLOTS))?;
    let base = slots.value().checked_sub(nav::proposed::SLOTS_FROM_PARAMETERS)?;
    let agent = controller.offset(nav::AGENT).read::<Address>()?;
    if agent.value() != base || agent.offset(nav::proposed::PARAMETERS_OWNER).read::<Address>()? != ship {
        return None;
    }
    Some(slots)
}

/// Read four packed xyz triples separately, then read both runtime references in one call.
pub fn transform(slots: Address, selector: u32, bank: &mut Bank) -> Option<[u64; 2]> {
    let state = slots.offset(selector.wrapping_mul(pathing_state::BANK_SIZE) as usize);
    for (i, xyz) in bank.transform.chunks_exact_mut(3).enumerate() {
        if !state.offset(i * pathing_state::proposed::VECTORS as usize).read_slice(xyz) {
            return None;
        }
    }
    state.offset(pathing_state::REFERENCES).read()
}
