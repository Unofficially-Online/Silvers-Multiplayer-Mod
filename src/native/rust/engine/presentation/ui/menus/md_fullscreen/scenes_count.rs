//! Once per step in the probe's frame, on every client (gate.md_media_frame): the install (kept C), and the
//! entries whose cutscene is in neither of the manager's lists leave the table (dropped without its end).
use core::sync::atomic::Ordering::SeqCst;

use x4::data::cutscene_manager;

use super::c_api;
use super::scenes_find::{listed, live, manager};
use super::state::STATE;

/// The live scenes after the upkeep (C: mfs_frame).
pub fn frame() -> i32 {
    let mut live_scenes = 0;
    if !live() {
        return 0;
    }
    c_api::install();
    let the_manager = manager();
    for e in &STATE.scenes {
        if e.used.get() == 0 {
            continue;
        }
        let (at, id) = (e.cutscene.get(), e.id.get());
        if !listed(the_manager, cutscene_manager::CUTSCENES, at, id)
            && !listed(the_manager, cutscene_manager::proposed::FINISHED, at, id)
        {
            e.clear();
            STATE.gone.fetch_add(1, SeqCst);
            continue;
        }
        live_scenes += 1;
    }
    live_scenes
}
