//! The COVER_SLOTS status row and the look row of one slot, written as C's snprintf calls wrote them.
use x4::guard::{self, Filter};
use x4::{Address, AtomicI64, CText, Ordering, Row, data};

use super::answers_resolve::can_for;
use super::c_api::{self, PLAYER_SLOTS};
use super::cover_read::faction_id;
use super::state::STATE;
use super::types::LAST_KEY_BYTES;

/// A counter's value.
fn count(counter: &AtomicI64) -> i64 {
    counter.load(Ordering::SeqCst)
}

/// "installed= keys= shown= held= none= failures= reads_slot= reads_stock= why= slots=" and the keys per slot
/// while the text fits (pcov_status).
pub fn status(row: &mut Row) {
    let c = &STATE.counts;
    row.append_text("installed=").append_int(c_api::installed()).append_text(" keys=");
    row.append_i64(count(&c.keys[0])).append_text("/").append_i64(count(&c.keys[1]));
    row.append_text(" shown=").append_i64(count(&c.shown)).append_text(" held=").append_i64(count(&c.held));
    row.append_text(" none=")
        .append_i64(count(&c.none))
        .append_text(" failures=")
        .append_i64(count(&c.faults));
    row.append_text(" reads_slot=");
    for (i, reads) in c.reads_slot.iter().enumerate() {
        if i > 0 {
            row.append_text("/");
        }
        row.append_i64(count(reads));
    }
    row.append_text(" reads_stock=");
    for (i, reads) in c.reads_stock.iter().enumerate() {
        if i > 0 {
            row.append_text("/");
        }
        row.append_i64(count(reads));
    }
    row.append_text(" why=").append_ctext(c_api::why()).append_text(" slots=");
    for k in 1..=PLAYER_SLOTS {
        if row.is_empty() || !row.fits() {
            break;
        }
        if k > 1 {
            row.append_text("/");
        }
        row.append_i64(count(&c.key_slots[k]));
    }
}

/// With the module off the look still measures X4's own state: its pins checked once, X4's functions filled
/// (the start of pcov_look).
fn ready_when_off() {
    if c_api::installed() != 0 || c_api::image_loaded() == 0 || !c_api::base().is_null() {
        return;
    }
    if c_api::pins_checked() == 0 {
        c_api::set_pins_checked(if c_api::check_pins_image() != 0 { 1 } else { -1 });
    }
    if c_api::pins_checked() == 1 {
        c_api::fns_init();
    }
}

/// A faction's ID, or "none" for no faction.
fn faction_or_none(faction: Address) -> CText {
    if faction.is_null() { CText::of(c"none") } else { faction_id(faction) }
}

/// The texts of the look row read inside C's crash guard: ship cover, player cover, ability, last, can.
struct Looked {
    /// The ship's cover owner's ID.
    ship_cover: CText,
    /// The player's cover owner's ID.
    player_cover: CText,
    /// The ability's faction for the ship.
    ability: CText,
    /// The last chosen cover faction.
    last: CText,
    /// The cooldown is over.
    can: u8,
}

/// The guarded reads of the look row (C's __try block).
fn look_inside(player: Address, ship: Address) -> Looked {
    let mut looked = Looked {
        ship_cover: CText::of(c"-"),
        player_cover: CText::of(c"-"),
        ability: CText::of(c"-"),
        last: CText::of(c"-"),
        can: 0,
    };
    if !ship.is_null() {
        looked.ship_cover = faction_or_none(ship.offset(data::object::COVER).load_plain::<Address>());
        looked.ability = faction_or_none(c_api::x4_ability(player, ship));
    }
    looked.player_cover = faction_or_none(player.offset(data::entity::COVER).load_plain::<Address>());
    looked.last = faction_or_none(player.offset(data::player::LAST_COVER_FACTION).load_plain::<Address>());
    let mut now = 0.0;
    looked.can = if c_api::time_now(&mut now) != 0 { can_for(player, now) } else { 0 };
    looked
}

/// Slot k's cover as the simulation holds it, read only, also with the module off: covers, ability, last,
/// stance, cooldown, last notice and key (pcov_look).
pub fn look(k: u32, row: &mut Row) {
    let player = if k == 1 {
        c_api::p1()
    } else if (2..=PLAYER_SLOTS as u32).contains(&k) {
        c_api::slot_player(k)
    } else {
        Address::NULL
    };
    ready_when_off();
    if c_api::base().is_null() || c_api::fns_ready() == 0 || player.is_null() {
        row.append_text("slot=").append_uint(k).append_text(" none");
        return;
    }
    let mut ship = Address::NULL;
    if k == 1 {
        if c_api::scope_slot() == 0 {
            ship = c_api::x4_occupied_ship();
        }
    } else if c_api::slot_seated(k) != 0 {
        ship = c_api::slot_ship(k);
    }
    let Ok(looked) = guard::catch(Filter::AccessViolation, || look_inside(player, ship)) else {
        row.append_text("slot=").append_uint(k).append_text(" fault");
        return;
    };
    let stance =
        if ship.is_null() { Address::NULL } else { ship.offset(data::ship::STANCE).load_plain::<Address>() };
    row.append_text("slot=").append_uint(k).append_text(" ship=");
    row.append_text(if ship.is_null() { "none" } else { "yes" }).append_text(" ship_cover=");
    row.append_ctext(looked.ship_cover).append_text(" player_cover=").append_ctext(looked.player_cover);
    row.append_text(" ability=").append_ctext(looked.ability).append_text(" last=").append_ctext(looked.last);
    row.append_text(" stance=").append_text(if stance.is_null() { "none" } else { "on" });
    row.append_text(" can=").append_uint(u32::from(looked.can)).append_text(" notice=");
    let in_slots = k as usize <= PLAYER_SLOTS;
    row.append_hex(if in_slots { u32::from(STATE.last_state.at(k as usize)) } else { 0 });
    row.append_text(" key=");
    if in_slots && STATE.last_key.at2(k as usize, 0) != 0 {
        let mut key = [0u8; LAST_KEY_BYTES];
        for (i, byte) in key.iter_mut().enumerate() {
            *byte = STATE.last_key.at2(k as usize, i);
        }
        let length = key.iter().position(|&byte| byte == 0).unwrap_or(LAST_KEY_BYTES);
        row.append_chars(&key[..length]);
    } else {
        row.append_text("-");
    }
}
