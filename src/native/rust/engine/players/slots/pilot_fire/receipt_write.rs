//! The PFIRE_1 receipt of the guns' state after the tick's walk (slot 6), and the guns as the receipt reads
//! them. With hybrid sectors an owning slot's guns are reloaded as before but stay out of the fold and the
//! firing count: they are its sector's state.
use core::sync::atomic::Ordering;

use x4::data::weapon;
use x4::{Address, CText, Row, lockstep};

use super::c_api;
use super::controller_resolve::class;
use super::lease_apply::controller_of;
use super::object_find::find;
use super::state::STATE;
use super::types::{DOMAIN, MISSILE_DOMAIN_MIX};

/// A gun's firing byte, last shot time (its bits) and magazine, read in that order; None when one is unreadable.
fn gun_state(gun: Address) -> Option<(u8, u64, u32)> {
    let active = gun.offset(weapon::IS_FIRING).read::<u8>()?;
    let last_bits = gun.offset(weapon::LAST_SHOT_TIME).read::<u64>()?;
    let magazine = gun.offset(weapon::MAGAZINE).read::<u32>()?;
    Some((active, last_bits, magazine))
}

/// The leased guns' fold and firing count; None when a gun could not be read (the receipt fails).
fn guns_fold(now: Option<f64>) -> Option<(u64, u32)> {
    let mut fold = 0u64;
    let mut firing = 0u32;
    let mut i = 0;
    while i < c_api::slot_count() as usize {
        let f = &STATE.slots[i];
        let mut g = 0;
        while f.leased.get() != 0 && g < f.count.get() as usize {
            let gun = &f.guns[g];
            g += 1;
            if find(gun.runtime.get()) != gun.object.get() {
                continue; // destroyed in this tick's walk
            }
            if let Some(now) = now {
                c_api::refill_magazine(gun.object.get(), now);
            }
            let Some((active, last_bits, magazine)) = gun_state(gun.object.get()) else {
                STATE.stage.set(CText::of(c"receipt"));
                STATE.failures.fetch_add(1, Ordering::SeqCst);
                return None;
            };
            if c_api::hybrid_private(i as u32 + 1) {
                continue;
            }
            firing += u32::from(active != 0);
            let detail = (u64::from(active) << 32) | u64::from(magazine);
            let seed = lockstep::seed(
                DOMAIN,
                c_api::issued(),
                c_api::slot_saved(i as u32),
                (g - 1) as u64,
                last_bits,
                detail,
            );
            fold = fold.wrapping_add(seed);
        }
        i += 1;
    }
    Some((fold, firing))
}

/// The missiles' part of the fold: per slot shooting, target, launchers.
fn missiles_fold() -> u64 {
    let mut fold = 0u64;
    let mut i = 0;
    while c_api::replay_missiles() && i < c_api::slot_count() as usize {
        if !c_api::hybrid_private(i as u32 + 1) {
            let m = &STATE.missiles[i];
            let shooting = m.shooting.get();
            let target = if shooting != 0 { m.target.get() } else { 0 };
            let seed = lockstep::seed(
                DOMAIN ^ MISSILE_DOMAIN_MIX,
                c_api::issued(),
                c_api::slot_saved(i as u32),
                u64::from(shooting),
                target,
                u64::from(m.count.get()),
            );
            fold = fold.wrapping_add(seed);
        }
        i += 1;
    }
    fold
}

/// Slot 6: "PFIRE_1:<tick>:<firing>:<fold>" and per slot ":M<shooting>.<launchers>" with the missile family;
/// false when a gun could not be read (pfire_frame_text).
pub fn frame_text(row: &mut Row) -> bool {
    let mut now = 0.0f64;
    let timed = c_api::now_into(&mut now);
    if !timed {
        STATE.counts.reload_skips.bump();
    }
    let Some((guns, firing)) = guns_fold(timed.then_some(now)) else { return false };
    let mut fold = guns.wrapping_add(missiles_fold());
    // every leased gun's aims since the last receipt (pilot_aim.h): the gimbals were the first to part
    fold = fold.wrapping_add(c_api::aim_receipt_take());
    STATE.counts.receipt_tick.set(c_api::issued());
    STATE.counts.receipt.set(fold);
    STATE.frame_firing.set(firing);
    row.append_text("PFIRE_1:").append_u64(c_api::issued()).append_text(":").append_uint(firing);
    row.append_text(":").append_hex64(fold);
    // Missiles: per slot shooting.launchers after the fold; the target is in the fold (runtime IDs agree on every
    // client).
    let mut i = 0;
    while !row.is_empty() && row.fits() && c_api::replay_missiles() && i < c_api::slot_count() as usize {
        row.append_text(if i > 0 { "/" } else { ":M" });
        if c_api::hybrid_private(i as u32 + 1) {
            row.append_text("h");
        } else {
            let m = &STATE.missiles[i];
            row.append_uint(m.shooting.get()).append_text(".").append_uint(m.count.get());
        }
        i += 1;
    }
    true
}

/// The guns as the receipt reads them, "slot:gun:active:last shot bits:magazine:controller class" joined by ",";
/// a gun that does not fit ends the text (pfire_guns_text).
pub fn guns_text(row: &mut Row) {
    let mut i = 0;
    while i < c_api::slot_count() as usize {
        let f = &STATE.slots[i];
        let mut g = 0;
        while f.leased.get() != 0 && g < f.count.get() as usize {
            let gun = &f.guns[g];
            let index = g as u32;
            g += 1;
            if find(gun.runtime.get()) != gun.object.get() {
                continue;
            }
            let Some((active, last_bits, magazine)) = gun_state(gun.object.get()) else { continue };
            let Some(controller) = controller_of(gun.object.get()) else { continue };
            let mark = row.mark();
            if !row.is_empty() {
                row.append_text(",");
            }
            row.append_uint(i as u32 + 1).append_text(":").append_uint(index).append_text(":");
            row.append_uint(u32::from(active)).append_text(":").append_hex64(last_bits).append_text(":");
            row.append_uint(magazine).append_text(":").append_ctext(class(controller));
            if !row.keep_whole(mark, 0) {
                return;
            }
        }
        i += 1;
    }
}
