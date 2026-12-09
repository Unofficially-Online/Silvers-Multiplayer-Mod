//! gate.scan_diag: what X4's can-scan test would find for this client's player and its soft target, part by part
//! (its control, the controlled ship, the ship's scan capability, the view, the target's view flags, the test).
//! Display only: a text for scripted tests; the one write (the scan field emptied for the question) is put back.
use x4::data::{capabilities, component, player, ship, thread_state};
use x4::guard::{self, Filter};
use x4::{Address, Row, image};

use super::c_api;
use super::state::STATE;
use super::types::{CAPABILITY_NONE, VIEW_BANKS};

/// What the guarded reading found.
struct Found {
    /// The player controls something (its control test with 0).
    control: i32,
    /// Objects in the player's controlled list.
    held: i32,
    /// The first ship up the parents is the first controlled object.
    first_is_ship: i32,
    /// The ship's scan capability bit, 0 when the table has none, -1 not read.
    bit: i32,
    /// This thread's view selector, -1 without the thread block.
    view: i32,
    /// The view cache's index and latest index.
    index: [u32; 2],
    /// The target's view flags in those two banks.
    flags: [u32; 2],
    /// What the player's scan field held.
    scanned: usize,
    /// X4's can-scan answer, -1 without the function.
    can: i32,
}

/// The guarded part: plain loads and X4's calls as C makes them inside its __try (C: scm_scan_diag's block).
fn read_found(player_object: Address, target: Address, tls: Address) -> Found {
    let mut found = Found {
        control: -1,
        held: 0,
        first_is_ship: 0,
        bit: -1,
        view: -1,
        index: [0; 2],
        flags: [0; 2],
        scanned: 0,
        can: -1,
    };
    found.control = i32::from(c_api::call_test(player_object, player::slot::CONTROLS_VSLOT, 0) != 0);
    let mut at = player_object.offset(player::CONTROLLED_OBJECTS).load_plain::<usize>();
    let end = player_object.offset(player::CONTROLLED_OBJECTS_END).load_plain::<usize>();
    let mut first = 0usize;
    while at != 0 && at < end {
        let item = Address::new(at).load_plain::<usize>();
        if item != 0 {
            if first == 0 {
                first = item;
            }
            found.held += 1;
        }
        at += size_of::<usize>();
    }
    let mut ship_object = player_object.offset(component::PARENT.offset).load_plain::<usize>();
    while ship_object != 0 {
        let class_ship = component::proposed::CLASS_SHIP as i32;
        if c_api::call_test(Address::new(ship_object), component::slot::IS_CLASS, class_ship) != 0 {
            break;
        }
        ship_object = Address::new(ship_object).offset(component::PARENT.offset).load_plain::<usize>();
    }
    found.first_is_ship = i32::from(ship_object != 0 && ship_object == first);
    if ship_object != 0 {
        let table = image::address(capabilities::global::CAPABILITY_TABLE.rva).read::<usize>().unwrap_or(0);
        if table != 0 {
            let scan_bit = Address::new(table)
                .offset(capabilities::proposed::CAPABILITY_TABLE_SCAN_BIT)
                .load_plain::<u8>();
            let have = Address::new(ship_object).offset(ship::CAPABILITIES).load_plain::<u64>();
            // x86's shift by the count's low six bits, as C's compiled shift of a u64
            found.bit = if scan_bit == CAPABILITY_NONE {
                0
            } else {
                (have.wrapping_shr(u32::from(scan_bit)) & 1) as i32
            };
        }
    }
    if !tls.is_null() {
        found.view = tls.offset(thread_state::VIEW_SELECTOR).load_plain::<i32>();
    }
    found.index[0] = image::load_value::<u32>(&component::global::VIEW_CACHE_INDEX);
    found.index[1] = image::load_value::<u32>(&component::global::VIEW_CACHE_LATEST_INDEX);
    for i in 0..2 {
        if found.index[i] < VIEW_BANKS {
            let bank = found.index[i] as usize * component::VIEW_CACHE_STRIDE;
            found.flags[i] = target.offset(bank + component::VIEW_BANK_FLAGS).load_plain::<u32>();
        }
    }
    found.scanned = player_object.offset(player::SCAN_TARGET).load_plain::<usize>();
    if STATE.functions.get().can.is_some() {
        player_object.offset(player::SCAN_TARGET).store_plain::<usize>(0);
        found.can = i32::from(c_api::can(player_object, target));
        player_object.offset(player::SCAN_TARGET).store_plain::<usize>(found.scanned);
    }
    found
}

/// The diagnosis row (C: scm_scan_diag; its length as snprintf's).
pub fn diagnosis(row: &mut Row) {
    let player_object = c_api::slot_player(c_api::own_slot());
    let tls = c_api::event_order_tls(); // outside the guarded block (see its note in event_order)
    let mut target = 0u64;
    let mut found_target = Address::new(0);
    let has_target = !player_object.is_null()
        && player_object.offset(player::proposed::SOFT_TARGET).read::<u64>().is_some_and(|id| {
            target = id;
            id != 0
        })
        && {
            found_target = c_api::component_of(target);
            !found_target.is_null()
        };
    if !has_target {
        row.int("player", i32::from(!player_object.is_null()));
        row.hex_u64("target", target);
        row.text("component", "0");
        return;
    }
    let Ok(found) = guard::catch(Filter::AccessViolation, || read_found(player_object, found_target, tls))
    else {
        row.word("fault");
        return;
    };
    row.int("control", found.control);
    row.key("held");
    row.append_int(found.held);
    row.append_text("/");
    row.append_int(found.first_is_ship);
    row.int("bit", found.bit);
    row.key("view");
    row.append_int(found.view);
    row.append_text("/");
    row.append_uint(found.index[0]);
    row.append_text("/");
    row.append_uint(found.index[1]);
    row.key("flags");
    row.append_hex_digits(found.flags[0], 8);
    row.append_text("/");
    row.append_hex_digits(found.flags[1], 8);
    row.int("scanning", i32::from(found.scanned == found_target.value()));
    row.int("can", found.can);
}
