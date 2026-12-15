//! Restore the player's saved groups, then give the suit the ammunition from that player's inventory.
use x4::Address;
use x4::data::{component, macro_data, player};
use x4::guard::{Filter, catch};

use super::suit_wares::{SuitMap, bounds, owner};
use super::x4_needs::{Description, Walk, group_size, launcher};
use super::{c_api, suit_state};

/// A non-empty table prevents the fallback even if the contents later fail validation.
fn has_groups(player: Address, at: usize) -> bool {
    !player.is_null() && bounds(player.offset(at)).is_some_and(|(first, end)| first < end)
}

/// The installer consumes the description even when the macro yields no weapon.
fn install(suit: Address, at: Address) -> Option<Address> {
    let table = Description::vtable();
    let item = at.read::<Address>().filter(|p| !p.is_null())?;
    let mut description = Description::new(table, item);
    let mut weapon = Address::NULL;
    suit_state::install_weapon(suit, &mut weapon, description.pointer());
    suit_state::description_end(description.pointer());
    (!weapon.is_null()).then_some(weapon)
}

/// Install each valid macro and group only the weapons X4 returns.
fn equip_table(suit: Address, table: Address, primary: u8) -> u32 {
    let Some((first, end)) = bounds(table) else {
        return 0;
    };
    let bytes = end.value() - first.value();
    let count = bytes / group_size();
    if !bytes.is_multiple_of(group_size()) || count > 32 {
        return 0;
    }
    let mut installed = 0;
    for group in 0..count {
        let Some((mut at, last)) = bounds(first.offset(group * group_size())) else {
            continue;
        };
        if (last.value() - at.value()) / 8 > 16 {
            continue;
        }
        while at < last {
            if let Some(weapon) = install(suit, at) {
                suit_state::group(suit, weapon, group as u32, primary);
                installed += 1;
            }
            at = at.offset(8);
        }
    }
    installed
}

/// Obtain both saved groups and both limits before either activation.
fn active_groups(suit: Address, from: Address) -> Option<[(i32, u32); 2]> {
    let primary = from.offset(player::SUIT_ACTIVE_PRIMARY).read()?;
    let secondary = from.offset(player::SUIT_ACTIVE_SECONDARY).read()?;
    let item = suit.offset(component::MACRO).read::<Address>().filter(|p| !p.is_null())?;
    let data = suit_state::macro_data(item);
    if data.is_null() {
        return None;
    }
    let primaries = data.offset(macro_data::proposed::SHIP_MACRO_PRIMARY_GROUPS).read()?;
    let secondaries = data.offset(macro_data::proposed::SHIP_MACRO_SECONDARY_GROUPS).read()?;
    Some([(primary, primaries), (secondary, secondaries)])
}

/// Commit the count after each complete table, keeping earlier work on a later fault.
fn groups(k: u32, suit: Address) {
    let mut from = c_api::slot_player(k);
    if !suit_state::can_install() || suit.is_null() {
        return;
    }
    let primary = player::SUIT_WEAPONS_PRIMARY;
    let secondary = player::SUIT_WEAPONS_SECONDARY;
    if !has_groups(from, primary) && !has_groups(from, secondary) {
        from = c_api::first_player();
    }
    if from.is_null() {
        return;
    }
    let mut installed = 0;
    let result = catch(Filter::AccessViolation, || {
        installed += equip_table(suit, from.offset(primary), 1);
        installed += equip_table(suit, from.offset(secondary), 0);
        if let Some(saved) = active_groups(suit, from) {
            for (i, (group, limit)) in saved.into_iter().enumerate() {
                if group >= 0 && (group as u32) < limit {
                    suit_state::activate(suit, group as u32, u8::from(i == 0));
                }
            }
        }
    });
    suit_state::weapons_add(installed);
    if result.is_err() {
        suit_state::equip_fault();
    }
}

/// Fill from the inventory only when the eject's tag resolves to a filter.
fn bombs(player: Address, map: &mut SuitMap) {
    let Some(inventory) = player.offset(player::INVENTORY).read::<Address>().filter(|p| !p.is_null()) else {
        return;
    };
    if let Some(tag) = suit_state::bomb_tag().read() {
        let filter = suit_state::tag_filter(tag);
        if !filter.is_null() {
            suit_state::fill(inventory, map, filter);
        }
    }
}

/// Read the current child only if the bucket contains the iterator's index.
fn child(bucket: Address, index: usize) -> Option<Address> {
    let (items, last) = bounds(bucket)?;
    if index >= (last.value() - items.value()) / 8 {
        return None;
    }
    items.offset(index * 8).read::<Address>().filter(|p| !p.is_null())
}

/// X4's walk ends at the null bucket or the eject's step limit.
fn load(children: Address, map: &mut SuitMap, chosen: Address, loaded: &mut u32) {
    let mut walk = Walk::new();
    walk.first(children);
    for _ in 0..256 {
        let bucket = walk.bucket();
        if bucket.is_null() {
            break;
        }
        if let Some(weapon) = child(bucket, walk.index()).filter(|&item| launcher(item)) {
            suit_state::load_ammo(weapon, map, chosen);
            *loaded += 1;
        }
        walk.advance();
    }
}

/// A fault counts the launchers already loaded and skips the remaining work, including any pending release.
pub fn ammo(k: u32, suit: Address) -> u32 {
    let player = owner(k);
    if player.is_null() || suit.is_null() || !suit_state::can_load() {
        return 0;
    }
    let mut map = SuitMap::open();
    let mut loaded = 0;
    let result = catch(Filter::AccessViolation, || {
        bombs(player, &mut map);
        let chosen = player.offset(player::BOMB_CHOSEN).read().unwrap_or(Address::NULL);
        if let Some(children) = suit.offset(component::CHILDREN).read::<Address>().filter(|p| !p.is_null()) {
            load(children, &mut map, chosen, &mut loaded);
        }
        map.close();
    });
    if result.is_err() {
        suit_state::suit_fault();
    }
    suit_state::launchers_add(loaded);
    loaded
}

/// Equip the seated suit in the eject's order.
pub fn equip(k: u32, suit: Address) {
    groups(k, suit);
    ammo(k, suit);
}
