//! Holders and their lifetimes: a holder's native ID, whether a record's holder was made due before, and the
//! SHAPE_LIFETIME rows of a record whose identity changed (C's shape_holder_id, shape_holder_seen,
//! shape_lifetime_observe).
use x4::data::{physics_body, physics_body_record, physics_shape_holder};
use x4::{Address, gate};

use super::c_api;
use super::state::{STATE, failure_count};
use super::types::*;

/// The holder's native ID: Some(0) without a holder, None when unreadable or 0 (C's shape_holder_id).
pub fn holder_id(holder: Address) -> Option<u64> {
    if holder.is_null() {
        return Some(0);
    }
    holder.offset(physics_shape_holder::proposed::ID).read::<u64>().filter(|&id| id != 0)
}

/// One of the actor's records (two for a ship, all for a dock) has this holder and ID made due (C's
/// shape_holder_seen).
pub fn holder_seen(actor: u32, holder: Address, id: u64) -> bool {
    let records = if c_api::actor_is_dock(actor) { RECORDS } else { 2 };
    let key = HolderKey { holder, id };
    (0..records).any(|i| STATE.initialized.at2(actor as usize - 1, i) == key)
}

/// The record's identity now: its holder, its body's BodyID (u32::MAX without a body), the holder's ID; None
/// when a read fails.
fn identity_now(record: Address, holder: Address) -> Option<Identity> {
    let body = record.offset(physics_body_record::proposed::BODY).read::<Address>()?;
    let body_id =
        if body.is_null() { u32::MAX } else { body.offset(physics_body::proposed::ID).read::<u32>()? };
    let holder_id = holder_id(holder)?;
    Some(Identity { record, holder, body_id, present: 1, holder_id })
}

/// A row (its index) when record `which` of `actor` holds another record, holder, body or holder ID than last
/// seen; off in a played session; a full ring loses rows, keeps the session (C's shape_lifetime_observe).
pub fn lifetime_observe(actor: u32, which: u32, record: Address, holder: Address) -> Option<usize> {
    if c_api::play_mode() {
        return None;
    }
    let Some(now) = identity_now(record, holder) else {
        failure_count();
        return None;
    };
    let (a, w) = (actor as usize - 1, which as usize);
    let old = STATE.identities.at2(a, w);
    if old.present != 0 && old == now {
        return None;
    }
    let count = STATE.lifetime_count.get();
    if count as usize == LIFETIMES {
        STATE.lifetime_dropped.bump();
        STATE.identities.set_at2(a, w, now);
        return None;
    }
    STATE.lifetime_count.set(count + 1);
    STATE.lifetime_calls.bump();
    let mut row = Lifetime::ZERO;
    row.tick = gate::tick();
    row.ordinal = STATE.lifetime_calls.get();
    row.actor = actor;
    row.which = which;
    row.before = old;
    STATE.identities.set_at2(a, w, now);
    row.after = now;
    row.seen = u32::from(!holder.is_null() && holder_seen(actor, holder, now.holder_id));
    if !holder.is_null() {
        match holder.offset(physics_shape_holder::proposed::DUE).read::<u64>() {
            Some(due) => row.due_before = due,
            None => failure_count(),
        }
    }
    STATE.lifetimes.set_at(count as usize, row);
    Some(count as usize)
}
