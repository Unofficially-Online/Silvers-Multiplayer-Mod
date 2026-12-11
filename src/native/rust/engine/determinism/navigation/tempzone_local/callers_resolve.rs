//! Whose call it is: the caller of CreateTempZone by its return address, FindZoneAt's caller under a stamp, and
//! whether the call is this client's own (the runtime IDs' UI rules, read from the stack).
use x4::data::{export, galaxy, map, mission_objective, sector};
use x4::{Address, image, os};

use super::c_api;
use super::state::STATE;
use super::types::{Caller, FRAMES, Finder};

/// What the stack says of a hooked call.
#[derive(Clone, Copy)]
pub struct Whose {
    /// This client's own call.
    pub local: bool,
    /// The objective route's call of the find-or-create is on the stack.
    pub objective: bool,
    /// FindZoneAt's caller (asked under a stamp only).
    pub finder: Finder,
}

/// Which caller a return address is, in the image at `base` (C's tzl_site).
pub fn caller_of(from: Address, base: Address) -> Caller {
    let at = |rva| image::address_in(base, rva).value();
    let from = from.value();
    if from == at(export::proposed::GET_ZONE_AT_RETURN_CREATE) {
        Caller::ZONE_AT
    } else if from == at(map::proposed::ORDER_DISPLAY_RETURN_CREATE) {
        Caller::MAP
    } else if from == at(galaxy::proposed::ROUTE_SEARCH_RETURN_CREATE) {
        Caller::ROUTE
    } else if from == at(map::proposed::BUILD_PLOT_PLACEMENT_RETURN_CREATE) {
        Caller::PLOT
    } else if from == at(sector::proposed::FIND_OR_CREATE_ZONE_AT_RETURN_CREATE) {
        Caller::FINDMAKE
    } else {
        Caller::OTHER
    }
}

/// FindZoneAt's caller: the frame right above the stamp's return in FindZoneAt (C's tzl_finder_of).
pub fn finder_of(frames: &[u32]) -> Finder {
    for i in 0..frames.len().saturating_sub(1) {
        if frames[i] == sector::proposed::FIND_ZONE_AT_RETURN_STAMP {
            let above = frames[i + 1];
            return if above == export::proposed::GET_ZONE_AT_RETURN_FIND {
                Finder::ZONE_AT
            } else if above == sector::proposed::FIND_OR_CREATE_ZONE_AT_RETURN_FIND {
                Finder::FINDMAKE
            } else {
                Finder::OTHER
            };
        }
    }
    Finder::OTHER
}

/// This client's own call by the runtime IDs' UI rules (C's tzl_local_native): the objective flag and the finder
/// are read from the same frames before the thread tests.
fn whose_native(want_finder: bool) -> Whose {
    let mut whose = Whose { local: false, objective: false, finder: Finder::OTHER };
    if !c_api::runtime_ids_local_on() || !c_api::runtime_ids_sealed() {
        return whose;
    }
    let mut frames = [0u32; FRAMES];
    let count = c_api::frames_of(&mut frames);
    let frames = &frames[..count];
    whose.objective = frames.contains(&mission_objective::proposed::ROUTE_RETURN_FIND_OR_CREATE);
    if want_finder {
        whose.finder = finder_of(frames);
    }
    whose.local = thread_is_local(frames);
    whose
}

/// The thread tests of C's tzl_local_native, in its order: an open presentation or a UI replay dispatch on the UI
/// thread, the runtime IDs' scope thread, a UI route on the stack, guidance_local's route on the stack.
fn thread_is_local(frames: &[u32]) -> bool {
    let me = os::thread_id();
    if me == c_api::ui_thread() && c_api::presentation_open() {
        return true;
    }
    if me == c_api::ui_thread() && c_api::replay_dispatch_depth() > 0 {
        return true;
    }
    let scope = c_api::runtime_ids_scope_thread();
    if scope != 0 && scope == me {
        return true;
    }
    if c_api::is_ui_route(frames) {
        return true;
    }
    c_api::guidance_local_on() && frames.contains(&c_api::guidance_route_return())
}

/// What the stack (or a C test's stand-in) says of this call (C's tzl_local).
pub fn whose(want_finder: bool) -> Whose {
    let Some(local) = STATE.tests.local.get() else {
        return whose_native(want_finder);
    };
    Whose {
        objective: STATE.tests.objective.get() != 0,
        finder: if want_finder { Finder(STATE.tests.finder.get()) } else { Finder::OTHER },
        local: c_api::local_test_call(local),
    }
}
