//! gate.actor (diagnostic): one sampled ship's state as one row for the probe: its attention, hull, the
//! navigation controller's two state banks and cache, the shield, the steering model, the spline's state,
//! the Agent's limits and stamps, the pilot, the navigation refresh and the banks' tails; a docking ship
//! answers its dock state instead. No raw pointer enters a row; a refusal is nil and
//! "stage=.. detail_rva=..". The other modules' state (the actor registry, the snapshot fixture, flight,
//! agent, shield, spline, dock) is asked of C.
use core::ffi::c_char;
use core::ptr;

use x4::data::{
    linear_flight_control_model, navigation_controller, pilot_role, spline_flight_control_model, universe_id,
};
use x4::lua::Lua;
use x4::{Address, CText, Row, float, image, os, tls};

use super::c_api;
use super::memory_read::{read_local, sample_read};
use super::pins_check::hash_ok;
use super::stops_finish;
use super::words_encode::hex_words;

/// X4's runtime-ID lookup (universe_id_map.find), pinned over its first 32 bytes before it is called.
const FIND_RVA: u32 = 0xced70;
/// The pin's length.
const FIND_PIN_LENGTH: u32 = 32;
/// The pin's SHA-256.
const FIND_PIN_SHA: &core::ffi::CStr = c"de126e38d2532250fc386f851f355cdb4812bf6b4507ace0549728e27505f268";
/// The largest runtime ID gate.actor takes (41 bits).
const NUMBER_MAX: f64 = 2_199_023_255_551.0;
/// A refusal's detail RVA is named only below this 9.00 RVA (inside the image).
const DETAIL_RVA_END: usize = 0x6fa_9000;
/// The bytes of the object sampled (through the hull at +0x280).
const OBJECT_BYTES: usize = 0x288;
/// The bytes of the controller sampled.
const CONTROLLER_BYTES: usize = 0xc0;
/// The object's runtime ID.
const OBJECT_ID: usize = 8;
/// The object's attention level (u32).
const OBJECT_ATTENTION: usize = 0x1ec;
/// The object's controller pointer.
const OBJECT_CONTROLLER: usize = 0x200;
/// The object's hull (a double).
const OBJECT_HULL: usize = 0x280;
/// The object's post table (16-byte entries, the entity at +8).
const OBJECT_POSTS: usize = 0x418;
/// The controller's state slots (the Agent's banks; the Agent starts 0xad0 before them).
const CONTROLLER_SLOTS: usize = 0x30;
/// The controller's parameter destination (the Agent itself when initialized).
const CONTROLLER_PARAMETERS: usize = 0x40;
/// The controller's cache (16 words).
const CONTROLLER_CACHE: usize = 0x60;
/// The controller's navigation refresh time (u64) and index (u32).
const CONTROLLER_REFRESH_TIME: usize = 0xc0;
/// See CONTROLLER_REFRESH_TIME.
const CONTROLLER_REFRESH_INDEX: usize = 0xc8;
/// The Agent's start before the controller's slots.
const AGENT_BEFORE_SLOTS: usize = 0xad0;
/// The Agent's steering model pointer.
const AGENT_MODEL: usize = 0xf10;
/// One state bank's bytes (the Agent's banks and the slots' banks alike).
const BANK_BYTES: usize = 0x1a0;
/// A bank's stamp.
const BANK_STAMP: usize = 0x178;
/// A bank's tail after its first 24 words.
const BANK_TAIL: usize = 0x60;
/// The words of a bank's head.
const BANK_WORDS: usize = 24;
/// The words of a bank's tail (0x140 bytes).
const TAIL_WORDS: usize = 0x140 / 4;
/// The words of the controller's cache.
const CACHE_WORDS: usize = 16;
/// The Agent's banks with limits.
const AGENT_BANKS: usize = 3;
/// The flight sample's model: its steering angles.
const MODEL_ANGLES: usize = 0x33c;
/// The spline model's vtable lies this far before its update entry (SPLINE_ENTRY).
const SPLINE_ENTRY_IN_VTABLE: usize = 0x70;
/// The pilot role's index.
const ROLE_INDEX: usize = 0x1b0;
/// The role indexes a post table holds.
const ROLE_INDEX_MAX: u64 = 64;
/// The pilot's controlled ships (8 bytes per role).
const PILOT_CONTROLLED: usize = 0x308;
/// The pilot's packed skill byte (piloting in the high nibble).
const PILOT_SKILL: usize = 0x3d6;
/// X4's per-thread block: the game time the census reads shields at.
const BLOCK_GAME_TIME: usize = 0x300;
/// The stop when a ship's navigation parameters cannot be built once (params_once).
const PARAMS_STOP: u32 = 36;
/// The stop when a ship's radar registration fails.
const RADAR_STOP: u32 = 64;
/// The largest snapshot fixture actor.
const SNAPSHOT_ACTORS: f64 = 12.0;
/// gate.actor's third argument: refresh the shield natively first (the session's call, boot phase 3).
const REFRESH_ONCE: f64 = 1.0;
/// The boot phase in which a shield refresh is allowed.
const REFRESH_PHASE: i32 = 3;
/// The bytes of a shield text.
const SHIELD_TEXT: usize = 192;
/// The bytes of a dock state text.
const DOCK_TEXT: usize = 512;
/// The bytes of a dock row.
const DOCK_ROW: usize = 1024;
/// The bytes of a ship's row.
const ACTOR_ROW: usize = 6144;

/// A finite whole number.
fn whole(n: f64) -> bool {
    n.is_finite() && float::floor(n) == n
}

/// `N` bytes at `at` (C's sample_read into a local).
fn sample<const N: usize>(at: Address) -> Option<[u8; N]> {
    let mut bytes = [0u8; N];
    sample_read(at, &mut bytes).then_some(bytes)
}

/// A 64-bit word at `at`.
fn sample_u64(at: Address) -> Option<u64> {
    sample::<8>(at).map(u64::from_le_bytes)
}

/// A pointer at `at`.
fn sample_address(at: Address) -> Option<Address> {
    sample_u64(at).map(|word| Address::new(word as usize))
}

/// `words.len()` (at most 80) 32-bit words at `at`.
fn sample_words(at: Address, words: &mut [u32]) -> bool {
    let mut bytes = [0u8; TAIL_WORDS * 4];
    let bytes = &mut bytes[..words.len() * 4];
    if !sample_read(at, bytes) {
        return false;
    }
    for (word, chunk) in words.iter_mut().zip(bytes.chunks_exact(4)) {
        *word = u32::from_le_bytes([chunk[0], chunk[1], chunk[2], chunk[3]]);
    }
    true
}

/// The 32-bit word at `offset` of a copy.
fn word_at(bytes: &[u8], offset: usize) -> u32 {
    u32::from_le_bytes([bytes[offset], bytes[offset + 1], bytes[offset + 2], bytes[offset + 3]])
}

/// The 64-bit word at `offset` of a copy.
fn u64_at(bytes: &[u8], offset: usize) -> u64 {
    let mut word = [0u8; 8];
    word.copy_from_slice(&bytes[offset..offset + 8]);
    u64::from_le_bytes(word)
}

/// `address - bytes` (C's pointer arithmetic, wrapping).
fn before(address: Address, bytes: usize) -> Address {
    Address::new(address.value().wrapping_sub(bytes))
}

/// C's X4R: the 9.00 RVA of an address in the image (the difference taken whatever the address).
fn rva_of(address: Address) -> u64 {
    image::rva900(address.value().wrapping_sub(image::base() as usize)) as u64
}

/// A C text in a buffer (up to its 0).
fn text_of(buffer: &[u8]) -> &[u8] {
    let end = buffer.iter().position(|&b| b == 0).unwrap_or(buffer.len());
    &buffer[..end]
}

/// Words as hex digits after a row's text.
fn append_words(row: &mut Row<'_>, words: &[u32]) {
    let mut digits = [0u8; TAIL_WORDS * 8 + 1];
    let n = hex_words(&mut digits, words);
    row.append_chars(&digits[..n]);
}

/// The row's bytes to Lua (as C's lua_pushlstring of the row's length; never past the buffer).
fn push_row(lua: &mut Lua, out: &[u8], n: usize) -> i32 {
    lua.push_text(&out[..n.min(out.len())]);
    1
}

/// actor_unavailable: nil and "stage=<stage> detail_rva=<x>" (the detail's 9.00 RVA when it lies in the
/// image, else 0).
fn unavailable(lua: &mut Lua, stage: &str, detail: Address) -> i32 {
    let value = detail.value();
    let base = image::base() as usize;
    let rva = if value >= base { image::rva900(value - base) } else { 0 };
    let rva = if value >= base && rva < DETAIL_RVA_END { rva as u64 } else { 0 };
    let mut message = [0u8; 128];
    let n = {
        let mut row = Row::begin(&mut message);
        row.append_text("stage=").append_text(stage).append_text(" detail_rva=").append_hex_u64(rva);
        row.len()
    };
    lua.push_nil();
    lua.push_text(&message[..n.min(message.len())]);
    2
}

/// The actor (1-based) as an index of the registry's tables; only for numbers actor_number_is_ship takes.
fn slot(actor: f64) -> u32 {
    float::to_u32_c(actor) - 1
}

/// A ship's actor number (C's actor_number_is_ship).
fn ship(actor: f64) -> bool {
    c_api::actor_number_is_ship_c(actor) != 0
}

/// The object's shield text into `out` (C's shield_state_at; `at` the census's game time or None).
fn shield_at(object: Address, out: &mut [u8; SHIELD_TEXT], at: Option<&f64>) -> bool {
    let at = at.map_or(ptr::null(), |time| time as *const f64);
    c_api::shield_state_at_c(object, out.as_mut_ptr().cast::<c_char>(), at) != 0
}

/// lua_dock_actor: a docking or undocking ship's row (its dock state, hull bits and shield).
fn dock_actor(lua: &mut Lua, object: Address, controller: Address, actor: f64) -> i32 {
    let mut shield = [0u8; SHIELD_TEXT];
    let mut dock = [0u8; DOCK_TEXT];
    let mut id = [0u8; 8];
    let mut hull = [0u8; 8];
    let mut attention = [0u8; 4];
    let read = ship(actor)
        && c_api::actor_component_c(slot(actor)) == object
        && read_local(object.offset(OBJECT_ID), &mut id)
        && u64::from_le_bytes(id) == c_api::actor_id_c(slot(actor))
        && c_api::dock_state_pins_c() != 0
        && c_api::dock_controller_state_c(controller, object, dock.as_mut_ptr().cast::<c_char>()) != 0
        && read_local(object.offset(OBJECT_HULL), &mut hull)
        && read_local(object.offset(OBJECT_ATTENTION), &mut attention)
        && c_api::shield_state_c(object, shield.as_mut_ptr().cast::<c_char>()) != 0;
    if !read {
        return unavailable(lua, "dock_state", Address::NULL);
    }
    let refresh = lua.number(3);
    if refresh != 0.0
        && (refresh != REFRESH_ONCE
            || c_api::boot_mode.get() == 0
            || c_api::boot_phase.get() != REFRESH_PHASE
            || c_api::shield_refresh_native_c(object) == 0
            || c_api::shield_state_c(object, shield.as_mut_ptr().cast::<c_char>()) == 0)
    {
        c_api::shield_refresh_failed_c();
        return unavailable(lua, "dock_shield", Address::NULL);
    }
    let mut out = [0u8; DOCK_ROW];
    let n = {
        let mut row = Row::begin(&mut out);
        row.append_text("attention=").append_uint(u32::from_le_bytes(attention));
        row.append_text(";hull_bits=").append_hex64(u64::from_le_bytes(hull));
        row.append_text(";shield=").append_chars(text_of(&shield));
        row.append_text(";controller=dock;dock_state=").append_chars(text_of(&dock));
        row.len()
    };
    push_row(lua, &out, n)
}

/// The lookup of a runtime ID: the tests' stand-in when set, else X4's (pinned by the guard).
fn find(map: Address, number: u64) -> Address {
    c_api::actor_find_c(map, number)
}

/// gate.actor(runtime ID, actor, refresh): the ship's row, or nil and the stage that refused.
pub fn actor(lua: &mut Lua) -> i32 {
    let number = lua.number(1);
    if c_api::stats_active_c() == 0
        || os::thread_id() != c_api::ui_thread.get()
        || !whole(number)
        || !(1.0..=NUMBER_MAX).contains(&number)
        || !hash_ok(image::address(FIND_RVA), FIND_PIN_LENGTH, CText::of(FIND_PIN_SHA))
    {
        return unavailable(lua, "guard", Address::NULL);
    }
    let map = image::load_global(&universe_id::global::MAP);
    let object = if map.is_null() { Address::NULL } else { find(map, float::to_u64_c(number)) };
    let Some(object_data) = sample::<OBJECT_BYTES>(object) else {
        return unavailable(lua, "object_read", Address::NULL);
    };
    let controller = Address::new(u64_at(&object_data, OBJECT_CONTROLLER) as usize);
    let Some(ctrl_data) = sample::<CONTROLLER_BYTES>(controller) else {
        return unavailable(lua, "controller_read", Address::NULL);
    };
    let vtable = Address::new(u64_at(&ctrl_data, 0) as usize);
    let actor = lua.number(2);
    if c_api::snapshot_configured_c() != 0
        && (1.0..=SNAPSHOT_ACTORS).contains(&actor)
        && float::floor(actor) == actor
        && (c_api::snapshot_enrolled_c(slot(actor)) == 0
            || c_api::actor_component_c(slot(actor)) != object
            || c_api::actor_id_c(slot(actor)) != float::to_u64_c(number))
    {
        return unavailable(lua, "snapshot_enrollment", Address::NULL);
    }
    if ship(actor)
        && c_api::dynamic_ship_c(slot(actor) + 1) != 0
        && (c_api::dynamic_prepared_c(slot(actor) + 1) == 0
            || c_api::actor_component_c(slot(actor)) != object
            || c_api::actor_id_c(slot(actor)) != float::to_u64_c(number))
    {
        return unavailable(lua, "dynamic_enrollment", Address::NULL);
    }
    let docking = image::address(c_api::dock_vtable_c());
    if vtable == docking || vtable == image::address(c_api::undock_vtable_c()) {
        return dock_actor(lua, object, controller, actor);
    }
    // A slot's PlayerController derives from NavigationController: the same fields on the same Agent.
    let slot_controller = c_api::pslot_vtable_is_copy_c(vtable.value()) != 0;
    if vtable != image::address(navigation_controller::global::VTABLE.rva) && !slot_controller {
        return unavailable(lua, "controller_type", vtable);
    }
    let slots = Address::new(u64_at(&ctrl_data, CONTROLLER_SLOTS) as usize);
    let agent = before(slots, AGENT_BEFORE_SLOTS);
    if ship(actor) {
        let i = slot(actor);
        c_api::actor_component_set_c(i, object);
        c_api::actor_id_set_c(i, u64_at(&object_data, OBJECT_ID));
        if c_api::gravidar_initial_c() != 0 && c_api::gravidar_register_c(i + 1) == 0 {
            stops_finish::finish(RADAR_STOP);
            return unavailable(lua, "radar_registration", Address::NULL);
        }
        if c_api::agent_installed_c() != 0 && !slots.is_null() {
            c_api::agent_sample_set_c(i, agent);
        }
        if c_api::params_enabled_c() != 0 && c_api::params_done_c(i) == 0 {
            let parameters = Address::new(u64_at(&ctrl_data, CONTROLLER_PARAMETERS) as usize);
            let write_index = image::load_value::<u32>(&navigation_controller::proposed::global::BANK_WRITE);
            let destination = parameters.offset(write_index as usize * BANK_BYTES);
            if slots.is_null()
                || parameters != agent
                || write_index > 1
                || c_api::agent_identity_c(i, parameters) == 0
                || c_api::params_once_c(i + 1, controller, destination) == 0
            {
                stops_finish::finish(PARAMS_STOP);
                return unavailable(lua, "parameter_initialization", Address::NULL);
            }
        }
    }
    let registered = c_api::flight_installed_c() != 0
        && ship(actor)
        && c_api::flight_register_c(slot(actor) + 1, slots) != 0;
    let index = image::load_value::<u32>(&navigation_controller::proposed::global::BANK_READ);
    if index > 1 {
        return unavailable(lua, "state_index", Address::NULL);
    }
    let mut state = [[0u32; BANK_WORDS]; 2];
    for (i, bank) in state.iter_mut().enumerate() {
        if !sample_words(slots.offset(i * BANK_BYTES), bank) {
            return unavailable(lua, "state_read", Address::NULL);
        }
    }
    let mut cache = [0u32; CACHE_WORDS];
    for (j, word) in cache.iter_mut().enumerate() {
        *word = word_at(&ctrl_data, CONTROLLER_CACHE + 4 * j);
    }
    let hull_bits = u64_at(&object_data, OBJECT_HULL);
    let hull = f64::from_bits(hull_bits);
    let attention = word_at(&object_data, OBJECT_ATTENTION);
    let current = index as usize;
    let mut out = [0u8; ACTOR_ROW];
    let mut row = Row::begin(&mut out);
    row.append_text("attention=").append_uint(attention);
    row.append_text(";hull=").append_general(hull, 17);
    row.append_text(";index=").append_uint(index).append_text(";current=");
    append_words(&mut row, &state[current]);
    row.append_text(";previous=");
    append_words(&mut row, &state[1 - current]);
    row.append_text(";cache=");
    append_words(&mut row, &cache);
    // native_gate_world_hash_shields: a shield read as the census does (a full recharge is max, time 0).
    let mut shield_now = [0u8; 8];
    let block = tls::x4_block();
    let shield_time = (c_api::shield_canonical_c() != 0
        && !block.is_null()
        && read_local(block.offset(BLOCK_GAME_TIME), &mut shield_now)
        && f64::from_le_bytes(shield_now).is_finite())
    .then(|| f64::from_le_bytes(shield_now));
    let mut shield = [0u8; SHIELD_TEXT];
    let shield_ok = shield_at(object, &mut shield, shield_time.as_ref());
    let refresh = lua.number(3);
    if refresh != 0.0
        && (refresh != REFRESH_ONCE
            || c_api::boot_mode.get() == 0
            || c_api::boot_phase.get() != REFRESH_PHASE
            || !ship(actor)
            || !shield_ok
            || c_api::shield_refresh_native_c(object) == 0
            // the session's call: read again as the first
            || !shield_at(object, &mut shield, shield_time.as_ref()))
    {
        c_api::shield_refresh_failed_c();
        return unavailable(lua, "shield_refresh", Address::NULL);
    }
    row.append_text(";hull_bits=").append_hex64(hull_bits);
    let shield_text: &[u8] = if shield_ok { text_of(&shield) } else { b"unavailable" };
    row.append_text(";shield=").append_chars(shield_text);
    if c_api::flight_initial_c() != 0 {
        let model = if registered { c_api::flight_model_c(slot(actor)) } else { Address::NULL };
        let angles = if registered { sample::<8>(model.offset(MODEL_ANGLES)) } else { None };
        if let Some(angles) = angles {
            row.append_text(";steering=").append_u64(c_api::flight_generation_c(slot(actor)));
            row.append_text(":").append_hex_digits(word_at(&angles, 0), 8);
            row.append_text(":").append_hex_digits(word_at(&angles, 4), 8);
        } else {
            let generation = if ship(actor) { c_api::flight_generation_c(slot(actor)) } else { 0 };
            let model = if slots.is_null() { None } else { sample_address(agent.offset(AGENT_MODEL)) };
            let Some(model) = model else {
                return unavailable(lua, "steering_model_read", Address::NULL);
            };
            if model.is_null() {
                row.append_text(";steering=none:").append_u64(generation);
            } else {
                let Some(model_vtable) = sample_address(model) else {
                    return unavailable(lua, "steering_type_read", Address::NULL);
                };
                if model_vtable == image::address(spline_flight_control_model::global::VTABLE.rva) {
                    row.append_text(";steering=spline:").append_u64(generation);
                } else if model_vtable == image::address(linear_flight_control_model::global::VTABLE.rva) {
                    // U::Path::LinearFlightControlModel: an NPC switches to it in some flight states.
                    row.append_text(";steering=linear:").append_u64(generation);
                } else if slot_controller {
                    row.append_text(";steering=slot:").append_u64(generation);
                    row.append_text(":").append_hex_u64(rva_of(model_vtable));
                } else {
                    row.append_text(";steering=unsupported:").append_hex_u64(rva_of(model_vtable));
                }
            }
        }
    }
    if c_api::spline_installed_c() != 0 {
        let model = if slots.is_null() { None } else { sample_address(agent.offset(AGENT_MODEL)) };
        let Some(model) = model else {
            return unavailable(lua, "spline_model_read", Address::NULL);
        };
        let model_vtable = if model.is_null() { Some(Address::NULL) } else { sample_address(model) };
        let Some(model_vtable) = model_vtable else {
            return unavailable(lua, "spline_type_read", Address::NULL);
        };
        let spline = before(image::address(c_api::spline_entry_c()), SPLINE_ENTRY_IN_VTABLE);
        if !model.is_null() && model_vtable == spline {
            let mut values = [0u32; 4];
            if c_api::spline_state_c(model, agent, values.as_mut_ptr()) == 0 {
                return unavailable(lua, "spline_state", model_vtable);
            }
            row.append_text(";spline_state=");
            for value in values {
                row.append_hex_digits(value, 8);
            }
        } else {
            row.append_text(";spline_state=none");
        }
    }
    if c_api::agent_installed_c() != 0 && ship(actor) && c_api::agent_identity_c(slot(actor), agent) != 0 {
        for j in 0..AGENT_BANKS {
            let bank = agent.offset(j * BANK_BYTES);
            let mut limits = [0u32; BANK_WORDS];
            if !sample_words(bank, &mut limits) {
                break;
            }
            let Some(stamp) = sample_u64(bank.offset(BANK_STAMP)) else {
                break;
            };
            row.append_text(";limits").append_uint(j as u32).append_text("=");
            append_words(&mut row, &limits);
            row.append_text(";stamp").append_uint(j as u32).append_text("=").append_hex64(stamp);
        }
        if let Some((skill, pilot_vtable)) = pilot_of(object) {
            row.append_text(";pilot_piloting=").append_uint(u32::from(skill >> 4));
            row.append_text(";pilot_packed=").append_hex_digits(u32::from(skill), 2);
            row.append_text(";pilot_vtable=").append_hex_u64(rva_of(pilot_vtable));
        }
    }
    // References, flags and padding: never in the portable digest; tells late waypoints from drift.
    let refresh_time = sample_u64(controller.offset(CONTROLLER_REFRESH_TIME));
    let refresh_index = sample::<4>(controller.offset(CONTROLLER_REFRESH_INDEX));
    let (Some(refresh_time), Some(refresh_index)) = (refresh_time, refresh_index) else {
        return unavailable(lua, "navigation_refresh", Address::NULL);
    };
    row.append_text(";nav_refresh=").append_hex64(refresh_time);
    row.append_text(":").append_uint(u32::from_le_bytes(refresh_index));
    for j in 0..2 {
        let bank = if j == 0 { current } else { 1 - current };
        let mut tail = [0u32; TAIL_WORDS];
        if !sample_words(slots.offset(bank * BANK_BYTES + BANK_TAIL), &mut tail) {
            return unavailable(lua, "state_tail", Address::NULL);
        }
        row.append_text(";nav_tail").append_uint(j as u32).append_text("=");
        append_words(&mut row, &tail);
    }
    let n = row.len();
    push_row(lua, &out, n)
}

/// The ship's pilot: its packed skill byte and vtable, when the pilot post's entity controls this ship.
fn pilot_of(object: Address) -> Option<(u8, Address)> {
    let role = sample_address(image::address(pilot_role::global::INSTANCE.rva))?;
    let role_index = sample_u64(role.offset(ROLE_INDEX)).filter(|&index| index < ROLE_INDEX_MAX)?;
    let posts = sample_address(object.offset(OBJECT_POSTS))?;
    let pilot = sample_address(posts.offset(role_index as usize * 16 + 8))?;
    let controlled = sample_address(pilot.offset(PILOT_CONTROLLED))?;
    let controlled_ship = sample_address(controlled.offset(role_index as usize * 8))?;
    if controlled_ship != object {
        return None;
    }
    let skill = sample::<1>(pilot.offset(PILOT_SKILL))?[0];
    let pilot_vtable = sample_address(pilot)?;
    Some((skill, pilot_vtable))
}
