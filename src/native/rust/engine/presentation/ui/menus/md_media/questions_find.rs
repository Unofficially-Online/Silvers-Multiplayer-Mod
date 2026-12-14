//! A notification's question on this client: an entry's interaction ID (checked against X4's handle table), the
//! sequence number of the notification that asks a given one, and the newest live question.
use x4::Address;
use x4::data::{interaction_descriptor, notification};

use super::c_api;
use super::pictures_find::{live, valid};
use super::state::STATE;
use super::types::Picture;

/// An entry's interaction ID on this client, checked against X4's handle table; 0 none (C: mdv_interaction_id).
pub fn interaction_id(picture: &Picture) -> i32 {
    let Some(interaction) = picture.note.get().offset(notification::INTERACTION).read::<Address>() else {
        return 0;
    };
    if interaction.is_null() {
        return 0;
    }
    let Some(id) = interaction.offset(interaction_descriptor::ID).read::<i32>() else {
        return 0;
    };
    if id <= 0 || !c_api::has_interaction_find() || c_api::interaction(id) != interaction {
        return 0;
    }
    id
}

/// The sequence number of the live notification whose question has this interaction ID here; 0 not one of ours
/// (C: mdv_interaction_seq).
pub fn interaction_seq(id: i32) -> u32 {
    if !live() || id <= 0 {
        return 0;
    }
    for picture in &STATE.pictures {
        if picture.used.get() != 0
            && let Some(e) = valid(picture)
            && interaction_id(e) == id
        {
            return e.seq.get();
        }
    }
    0
}

/// The interaction ID of the newest live notification that asks something; 0 none (C: mdv_question).
pub fn question() -> i32 {
    let (mut best, mut seq) = (0, 0);
    if !live() {
        return 0;
    }
    for picture in &STATE.pictures {
        if picture.used.get() == 0 {
            continue;
        }
        let Some(e) = valid(picture) else {
            continue;
        };
        let id = interaction_id(e);
        if id != 0 && e.seq.get() > seq {
            seq = e.seq.get();
            best = id;
        }
    }
    best
}
