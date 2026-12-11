//! The soft target's route: whose call reached X4's soft-target function. Outside the local phases MD's
//! set_player_target / clear_player_target (named by their return addresses above the function) run at once; the
//! UI's own call on the frame thread becomes an event of this client's slot; anything else is refused. A route the
//! walk cannot unwind is "not MD" (C's ui_replay/target.h).
use x4::data::{md_clear_player_target_action, md_set_player_target_action};
use x4::guard::{self, Filter, FrameWalk};
use x4::{Address, Ordering, image, os};

use super::state::STATE;
use super::types::{PAGE, ROUTE_DEPTH, ROUTE_OWN, ROUTE_SHOWN, Route};
use super::{c_api, events_push};

/// The image return addresses (9.00 RVAs) above the walk's frame by the unwind tables (ours unwound, not listed);
/// stops at the first frame without a table (C's uirep_route_unwind).
pub fn unwind(mut walk: FrameWalk, base: Address, frames: &mut [u32]) -> usize {
    let mut n = 0;
    let mut step = 0;
    while n < frames.len() && step < 2 * ROUTE_DEPTH {
        if !walk.step_by_table() {
            break;
        }
        let rip = walk.rip();
        if rip == 0 {
            break;
        }
        if rip >= base.value() as u64 {
            let rva = image::rva900((rip - base.value() as u64) as usize);
            if rva < image::IMAGE_SPAN as usize {
                frames[n] = rva as u32;
                n += 1;
            }
        }
        step += 1;
    }
    n
}

// The stride runs in the soft-target function's own frame and moves no stack before its call: the context there is
// that function's at the block; the walk goes on from the block's resume.
/// From the stub: our frames up to the stride on the replay's page, then the image frames above the block (C's
/// uirep_route_walk); a fault counts and ends the walk.
#[inline(never)]
fn route_walk(site: u32, frames: &mut [u32; ROUTE_DEPTH]) -> usize {
    STATE.target.route_reached.store(0, Ordering::SeqCst);
    // this function's frame, as C's RtlCaptureContext inside its __try
    let walk = FrameWalk::here();
    let walked = guard::catch(Filter::AccessViolation, move || {
        let mut walk = walk;
        let mut found = [0u32; ROUTE_DEPTH];
        let page = c_api::replay_page().value() as u64;
        let mut own = 0;
        let mut reached = false;
        while page != 0 && own < ROUTE_OWN {
            if walk.rip() >= page && walk.rip() < page + PAGE {
                reached = true;
                break;
            }
            if !walk.step_by_table() {
                break;
            }
            own += 1;
        }
        let mut n = 0;
        if reached {
            STATE.target.route_reached.store(1, Ordering::SeqCst);
            let base = c_api::pnat_base();
            walk.set_rip(image::address_in(base, c_api::site_resume(site)).value() as u64);
            n = unwind(walk, base, &mut found);
        }
        (n, found)
    });
    match walked {
        Ok((n, found)) => {
            frames[..n].copy_from_slice(&found[..n]);
            n
        }
        Err(_) => {
            STATE.target.route_faults.fetch_add(1, Ordering::SeqCst);
            0
        }
    }
}

/// What a soft target block's call is: the capture of this client's slot, X4's function at once, or nothing (C's
/// uirep_target_route).
pub fn target_route(site: u32) -> Route {
    if events_push::capture_now() {
        return Route::Capture; // a local phase
    }
    if STATE.replaying.load(Ordering::SeqCst) != 0 || STATE.stopped.get() != 0 {
        return Route::Stock;
    }
    let mut frames = [0u32; ROUTE_DEPTH];
    let n = match STATE.target.route_override.get() {
        Some(test) => c_api::call_route_test(test, site, &mut frames),
        None => route_walk(site, &mut frames),
    }
    .min(ROUTE_DEPTH);
    let md = [
        md_set_player_target_action::proposed::EXECUTE_UI_RETURN,
        md_clear_player_target_action::proposed::EXECUTE_UI_RETURN,
    ];
    if frames[..n].iter().any(|frame| md.contains(frame)) {
        STATE.target.md.fetch_add(1, Ordering::SeqCst);
        return Route::Stock;
    }
    if os::thread_id() != c_api::ui_thread() {
        STATE.target.ui_refused.fetch_add(1, Ordering::SeqCst);
        return Route::Refuse;
    }
    let shown = n.min(ROUTE_SHOWN);
    let mut last = STATE.target.route_last.get();
    last[..shown].copy_from_slice(&frames[..shown]);
    STATE.target.route_last.set(last);
    STATE.target.route_last_count.set(shown as u32);
    STATE.target.ui.fetch_add(1, Ordering::SeqCst);
    Route::Capture
}
