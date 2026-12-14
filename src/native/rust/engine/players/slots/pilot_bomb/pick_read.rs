//! The capturing client's pick of this tick into its record (pilot_stock's capture, with the trigger): the
//! camera pick of the player this client presents, else of X4's player; the first with a pick, by portable ID.
use x4::{Address, Ordering, data, math};

use super::c_api;
use super::state::STATE;
use super::types::PICK_BYTES;

/// C's `a >= b` of two floats (false when either is a NaN).
fn at_least(a: f32, b: f32) -> bool {
    matches!(a.partial_cmp(&b), Some(core::cmp::Ordering::Greater | core::cmp::Ordering::Equal))
}

/// C's `a > b` of two floats (false when either is a NaN).
fn above(a: f32, b: f32) -> bool {
    a.partial_cmp(&b) == Some(core::cmp::Ordering::Greater)
}

/// The float at `offset` of a pick block.
fn float_at(block: &[u8; PICK_BYTES], offset: usize) -> f32 {
    f32::from_ne_bytes([block[offset], block[offset + 1], block[offset + 2], block[offset + 3]])
}

/// The word at `offset` of a pick block.
fn word_at(block: &[u8; PICK_BYTES], offset: usize) -> u64 {
    let mut bytes = [0u8; 8];
    bytes.copy_from_slice(&block[offset..offset + 8]);
    u64::from_ne_bytes(bytes)
}

/// Four floats from `offset` of a pick block.
fn floats_at(block: &[u8; PICK_BYTES], offset: usize) -> [f32; 4] {
    [0, 1, 2, 3].map(|i| float_at(block, offset + 4 * i))
}

/// The portable ID of a runtime ID (the tests', else world_identity's).
fn portable_of(runtime: u64) -> u64 {
    match STATE.tests.portable.get() {
        Some(test) => c_api::call_portable_test(test, runtime),
        None => c_api::portable(runtime),
    }
}

/// Notes the raw picks of one player for the status: its pick's distance and component, then its cursor pick's.
fn note_raw(player: Address, which: usize, distance: f32, component: u64) {
    STATE.raw_distance.with_mut(|raw| raw[which][0] = distance);
    STATE.raw_component.with_mut(|raw| raw[which][0] = u8::from(component != 0));
    let mut cursor = [0u8; PICK_BYTES];
    if player.offset(data::player::CURSOR_PICK).read_into(&mut cursor) {
        let cursor_distance = float_at(&cursor, data::player_pick::proposed::DISTANCE_20);
        let cursor_component = word_at(&cursor, data::player_pick::proposed::COMPONENT_28);
        STATE.raw_distance.with_mut(|raw| raw[which][1] = cursor_distance);
        STATE.raw_component.with_mut(|raw| raw[which][1] = u8::from(cursor_component != 0));
    }
}

/// One player's camera pick into the record: 1 written, 0 none, -1 a pick without a portable ID (pbomb_pick_of).
fn pick_of(player: Address, record: Address, which: usize) -> i32 {
    let mut block = [0u8; PICK_BYTES];
    if player.is_null() || !player.offset(data::player::PICK_POINT).read_into(&mut block) {
        return 0;
    }
    let distance = float_at(&block, data::player_pick::proposed::DISTANCE_20);
    let component = word_at(&block, data::player_pick::proposed::COMPONENT_28);
    note_raw(player, which, distance, component);
    if !at_least(distance, 0.0) || !distance.is_finite() || component == 0 {
        return 0;
    }
    let runtime = Address::new(component as usize).offset(data::component::RUNTIME_ID.offset).read::<u64>();
    let Some(runtime) = runtime.filter(|&runtime| runtime != 0) else { return 0 };
    let point = floats_at(&block, 0);
    let vector = floats_at(&block, data::player_pick::proposed::VECTOR);
    if (0..4).any(|i| !point[i].is_finite() || !vector[i].is_finite()) {
        return 0;
    }
    let pick = portable_of(runtime);
    if pick == 0 {
        return -1;
    }
    c_api::set_record_pick(record, pick);
    for i in 0..4 {
        c_api::set_record_point(record, i, point[i as usize]);
    }
    for i in 0..4 {
        c_api::set_record_vector(record, i, vector[i as usize]);
    }
    c_api::set_record_distance(record, distance);
    1
}

/// The soft target's object of the presented player: the tests', else this client's selection for its slot
/// (when the UI replay does not carry targets) or the player's soft target, by its runtime ID.
fn soft_target(player: Address) -> Address {
    if let Some(test) = STATE.tests.target.get() {
        return c_api::call_target_test(test, player);
    }
    let runtime = if !c_api::view_slot_player().is_null() && c_api::replay_carries_targets() == 0 {
        c_api::view_slot_target()
    } else {
        player.offset(data::player::proposed::SOFT_TARGET).read::<u64>().unwrap_or(0)
    };
    if runtime != 0 { c_api::fire_find(runtime) } else { Address::NULL }
}

/// Test only: the presented player's soft target as the pick, in the frame and layout of X4's
/// (pbomb_scripted_pick).
fn scripted_pick(player: Address, record: Address) -> bool {
    if player.is_null() || !c_api::transform_set() || !c_api::zone_set() {
        return false;
    }
    let target = soft_target(player);
    if target.is_null() {
        return false;
    }
    let Some(runtime) = target.offset(data::component::RUNTIME_ID.offset).read::<u64>() else { return false };
    if runtime == 0 {
        return false;
    }
    let zone = c_api::zone_of(player);
    if zone.is_null() {
        return false;
    }
    let pick = portable_of(runtime);
    if pick == 0 {
        return false;
    }
    let origin = [0.0f32; 3];
    let at = c_api::apply(&c_api::frame_of(target, zone), &origin);
    let me = c_api::apply(&c_api::frame_of(player, zone), &origin);
    let d = [me[0] - at[0], me[1] - at[1], me[2] - at[2]];
    let length = math::sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if !length.is_finite() || !above(length, 0.0) {
        return false;
    }
    c_api::set_record_pick(record, pick);
    c_api::set_record_distance(record, length);
    for i in 0..3 {
        c_api::set_record_point(record, i, at[i as usize]);
        c_api::set_record_vector(record, i, d[i as usize] / length);
    }
    c_api::set_record_point(record, 3, 0.0);
    c_api::set_record_vector(record, 3, 0.0);
    true
}

/// The capture (pbomb_capture_pick): the presented player's pick, else X4's player's; the scripted soft target in
/// tests; counted by where it came from; 1 written.
pub fn capture_pick(record: Address) -> i32 {
    let players = [c_api::view_slot_player(), c_api::native_player()];
    let mut unportable = false;
    for (i, &player) in players.iter().enumerate() {
        if player.is_null() || (i > 0 && player == players[0]) {
            continue;
        }
        let got = pick_of(player, record, i);
        if got > 0 {
            STATE.counts.captured.fetch_add(1, Ordering::SeqCst);
            STATE.counts.capture_from[i].fetch_add(1, Ordering::SeqCst);
            return 1;
        }
        if got < 0 {
            unportable = true;
        }
    }
    let presented = if players[0].is_null() { players[1] } else { players[0] };
    if STATE.script.get() != 0 && scripted_pick(presented, record) {
        STATE.counts.capture_script.fetch_add(1, Ordering::SeqCst);
        return 1;
    }
    let counter = if unportable { &STATE.counts.capture_unportable } else { &STATE.counts.capture_none };
    counter.fetch_add(1, Ordering::SeqCst);
    0
}
