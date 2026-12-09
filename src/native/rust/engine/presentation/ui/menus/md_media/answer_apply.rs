//! The apply of a captured answer, every client at one tick: the question of notification `seq` is answered as
//! the UI's call does (X4's raise of the interaction).
use core::sync::atomic::Ordering::SeqCst;

use x4::Address;
use x4::data::notification_manager;
use x4::image;

use super::c_api;
use super::pictures_find::{live, valid};
use super::questions_find::interaction_id;
use super::state::STATE;

/// 1 the event is raised, 0 the notification or its question is gone, the same everywhere (C: mdv_answer).
pub fn answer(seq: u32) -> i32 {
    if !live() || seq == 0 || !c_api::has_raise() {
        return 0;
    }
    let notes =
        image::address_in(STATE.base.get(), notification_manager::global::INSTANCE.rva).read::<Address>();
    let Some(notes) = notes.filter(|notes| !notes.is_null()) else {
        return 0;
    };
    if let Some(picture) = STATE.pictures.iter().find(|e| e.used.get() != 0 && e.seq.get() == seq) {
        let id = valid(picture).map_or(0, interaction_id);
        if id != 0 {
            c_api::raise(notes, id);
            STATE.answers.fetch_add(1, SeqCst);
            return 1;
        }
    }
    STATE.answers_gone.fetch_add(1, SeqCst);
    0
}
