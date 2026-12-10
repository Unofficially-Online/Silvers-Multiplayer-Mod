//! The two keys: X4's handler cases TOGGLE_COVER (0x71c2a1) and TOGGLE_STANCE (0x71c3e8) restated for the
//! singleton (the slot's player in its scope), and X4's notice, shown on the slot's own client only.
use x4::{Address, Ordering, data, image};

use super::c_api::{self, PLAYER_SLOTS};
use super::cover_read::{entry, has_cover, own_slot, set_cover};
use super::state::STATE;

/// The notice states (X4's input feedback): on, off, nothing to cover with.
const STATE_ON: i32 = data::ui::proposed::INPUT_FEEDBACK_STATE_ACTIVATED as i32;
/// The notice state "off".
const STATE_OFF: i32 = data::ui::proposed::INPUT_FEEDBACK_STATE_DEACTIVATED as i32;
/// The notice state "unavailable".
const STATE_NONE: i32 = data::ui::proposed::INPUT_FEEDBACK_STATE_UNAVAILABLE as i32;
/// The cover key's action ID.
pub const KEY_COVER: i32 = data::input::proposed::ACTION_TOGGLE_COVER as i32;
/// The stance key's action ID.
pub const KEY_STANCE: i32 = data::input::proposed::ACTION_TOGGLE_STANCE as i32;

/// Counts a key with nothing to do.
fn count_none() {
    STATE.counts.none.fetch_add(1, Ordering::SeqCst);
}

/// The slot's key notice: the cover key's state is noted per slot; X4's notice runs on the slot's own client only
/// (pcov_notice).
fn notice(slot: u32, action: i32, state: i32) {
    if slot as usize <= PLAYER_SLOTS && action == KEY_COVER {
        STATE.last_state.set_at(slot as usize, state as u8);
    }
    if slot != own_slot() {
        STATE.counts.held.fetch_add(1, Ordering::SeqCst);
        return;
    }
    STATE.counts.shown.fetch_add(1, Ordering::SeqCst);
    let base = c_api::base();
    let owner = image::address_in(base, data::input::global::FEEDBACK_MANAGER.rva).load_plain::<Address>();
    let kind = data::ui::proposed::ACTION_NOTICE_KIND as i32;
    c_api::x4_notice(
        owner,
        action,
        state,
        kind,
        image::address_in(base, data::string::global::EMPTY_STRING.rva),
    );
}

/// The cover case for the player: the ship's cover ability (a story's) toggles its faction; else a coverable
/// ship toggles the player's last chosen cover; the notice says which (pcov_cover_key).
pub fn cover_key(slot: u32, player: Address) {
    let ship = c_api::x4_occupied_ship();
    if ship.is_null() {
        count_none();
        return;
    }
    let faction = c_api::x4_ability(player, ship);
    if !faction.is_null() {
        notice(slot, KEY_COVER, if has_cover(player) { STATE_OFF } else { STATE_ON });
        set_cover(ship, if has_cover(player) { Address::NULL } else { faction });
        return;
    }
    let coverable = entry(ship, data::controllable::slot::IS_PLAYER_COVERABLE_VSLOT);
    if c_api::call_coverable(coverable, ship) == 0 {
        count_none();
        return;
    }
    let last = player.offset(data::player::LAST_COVER_FACTION).load_plain::<Address>();
    let state = if has_cover(player) {
        STATE_OFF
    } else if !last.is_null() {
        STATE_ON
    } else {
        STATE_NONE
    };
    notice(slot, KEY_COVER, state);
    set_cover(ship, if has_cover(player) { Address::NULL } else { last });
}

/// The ship's defaults (X4's macro data of its macro).
fn ship_defaults(ship: Address) -> Address {
    c_api::x4_defaults(ship.offset(data::component::MACRO).load_plain::<Address>())
}

/// The stance case: the next stance of the ship's list; after the last, none when the defaults' wrap word is 0,
/// else the first again (pcov_stance_key).
pub fn stance_key(slot: u32) {
    let ship = c_api::x4_occupied_ship();
    if ship.is_null() {
        count_none();
        return;
    }
    let stances = ship_defaults(ship).offset(data::ship_defaults::proposed::STANCES);
    let begin = stances.load_plain::<Address>();
    let end = stances.offset(size_of::<Address>()).load_plain::<Address>();
    if begin == end || c_api::x4_stance_can(ship) == 0 {
        count_none();
        return;
    }
    let current = ship.offset(data::ship::STANCE).load_plain::<Address>();
    let mut next = Address::NULL;
    if current.is_null() {
        next = begin.load_plain::<Address>();
    } else {
        let mut at = begin;
        while at != end && at.load_plain::<Address>() != current {
            at = at.offset(size_of::<Address>());
        }
        if elements(begin, at).wrapping_add(1) < elements(begin, end) {
            next = at.offset(size_of::<Address>()).load_plain::<Address>();
        } else if ship_defaults(ship).offset(data::ship_defaults::proposed::STANCE_WRAPS).load_plain::<u64>()
            != 0
        {
            next = begin.load_plain::<Address>();
        }
    }
    notice(slot, KEY_STANCE, STATE_ON);
    if next.is_null() {
        c_api::x4_stance_off(ship);
    } else {
        c_api::x4_stance_set(ship, next);
    }
}

/// C's `(size_t)(to - from)` of two `unsigned char **`: the pointer difference in elements, as size_t.
fn elements(from: Address, to: Address) -> usize {
    ((to.value() as isize).wrapping_sub(from.value() as isize) / size_of::<Address>() as isize) as usize
}
