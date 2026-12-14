//! The fifteen sites' rules: X4's answer first, then, when it asked about a highway, the highway's player in its
//! place (out kinds), or the asking player 2..N ship's own ID (the ID kind). Every input is the simulation's.
use core::sync::atomic::Ordering;

use x4::Address;
use x4::data::movement_controller;

use super::c_api::{PLAYER_SLOTS, id_native, out_native, seated_ship, site_context, site_kind};
use super::records_find::find_player;
use super::records_set::{clear_record, set_record};
use super::ships_read::{find_highway, find_slot, is_in_highway, read_id};
use super::state::STATE;
use super::types::{context, kind};

/// The highway of a site's context: the object's, or for a controller its owner's; None none or unreadable.
fn resolve_context_highway(context_kind: u32, ctx: Address) -> Option<Address> {
    let mut object = ctx;
    if context_kind == context::CONTROLLER && !ctx.is_null() {
        object = ctx.offset(movement_controller::OWNER).read::<Address>()?;
    }
    find_highway(object)
}

/// The camera and ship kinds of site `i`: X4's call (rcx `unused`, out in rdx) answered, then `*out` replaced by
/// the context's highway player, or at an add / remove by the entering / leaving slot ship. Returns X4's result.
pub fn resolve_out(i: u32, unused: Address, out: Address, ctx: Address, highway_object: Address) -> Address {
    let site = site_kind(i);
    let answer = out_native(site, unused, out);
    STATE.calls[site as usize].fetch_add(1, Ordering::SeqCst);
    if !STATE.installed.is_set() || out.is_null() {
        return answer;
    }
    let native = out.load_plain::<Address>();
    let context_kind = site_context(i);
    if context_kind == context::OBJECT || context_kind == context::CONTROLLER {
        let Some(at) = resolve_context_highway(context_kind, ctx) else {
            STATE.no_highway.fetch_add(1, Ordering::SeqCst);
            return answer;
        };
        let player = find_player(at, native);
        if !player.is_null() && player != native {
            out.store_plain(player);
            STATE.follow.fetch_add(1, Ordering::SeqCst);
        }
        return answer;
    }
    // A ship entering or leaving: every slot ship that enters (never the scene's traffic), recorded when its
    // highway has no player yet; a leaving one that was the recorded player.
    if ctx.is_null() || ctx == native || highway_object.is_null() || find_slot(ctx) == 0 {
        return answer;
    }
    if context_kind == context::ADD {
        let beside_native = !native.is_null() && is_in_highway(native, highway_object);
        if !beside_native && set_record(highway_object, ctx) {
            STATE.players.fetch_add(1, Ordering::SeqCst);
        } else {
            // Beside X4's own player or another slot's recorded one (or the table full).
            STATE.shared.fetch_add(1, Ordering::SeqCst);
        }
        out.store_plain(ctx);
    } else if clear_record(highway_object, ctx) {
        out.store_plain(ctx);
        STATE.players.fetch_add(1, Ordering::SeqCst);
    }
    answer
}

/// The ID kind (rcx X4's, the ship's runtime ID in rdx): that ID when its ship is a seated slot 2..N ship in a
/// highway, else X4's answer.
pub fn resolve_id(_i: u32, rcx: Address, id: u64) -> u64 {
    let answer = id_native(rcx);
    STATE.calls[kind::ID as usize].fetch_add(1, Ordering::SeqCst);
    if !STATE.installed.is_set() || id == 0 || id == answer {
        return answer;
    }
    for k in 2..=PLAYER_SLOTS {
        let ship = seated_ship(k);
        if ship.is_null() || read_id(ship) != id {
            continue;
        }
        if let Some(highway_object) = find_highway(ship)
            && is_in_highway(ship, highway_object)
        {
            STATE.ids.fetch_add(1, Ordering::SeqCst);
            return id;
        }
        return answer;
    }
    answer
}
