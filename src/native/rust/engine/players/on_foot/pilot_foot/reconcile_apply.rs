//! K1 on every live pass: this client's controls-enabled and contexts-requested bytes, X4's refreshes, keys and
//! UI as its own slot wants them.
use x4::data::{player_controller, walking_bank};

use super::keys_apply;
use super::posts_resolve::seated_off_controls;
use super::spaces_resolve::{canon_lock, k1, own_seated, own_walking};
use super::state::{STATE, count};
use super::types::{FootState, SPACE_RECORD_ID, kind};
use super::{at, base, c_api};

/// X4's "contexts requested" byte of the PlayerController.
fn contexts_requested() -> x4::Address {
    at(player_controller::global::INPUT_CONTEXTS_REQUESTED.rva)
}

/// This client's contexts, keys and UI as its own slot wants them (pfoot_k1_reconcile).
pub fn reconcile() {
    if !k1() || base().is_null() {
        return;
    }
    let flight = contexts_requested().load_plain::<u8>();
    let walking = at(walking_bank::global::CONTEXTS_REQUESTED.rva).load_plain::<u8>();
    let own = own_seated();
    let enabled = at(player_controller::global::INPUT_CONTROLS_STARTED.rva);
    // An open edge this client's own slot made true meanwhile: its own now, recorded.
    let held = STATE.k1_held.get();
    if held > 0 && !own {
        let _ = c_api::record_event(kind::SPACE, SPACE_RECORD_ID, 0);
        STATE.k1_held.set(0);
    } else if held < 0 && own {
        let _ = c_api::record_event(kind::SPACE, SPACE_RECORD_ID, 1);
        STATE.k1_held.set(0);
    }
    // The controls' enabled byte as this client's own slot has it, before X4's refresh reads it. Slot 1 seated
    // with X4's own PlayerController has it set, only while this window is active (cursor capture).
    let canon = c_api::capture_slot() < 2
        && own
        && STATE.state.get() == FootState::SEATED
        && c_api::canonical_holds_ours() != 0
        && c_api::focused() != 0;
    if own
        && enabled.load_plain::<u8>() == 0
        && (STATE.k1_held.get() > 0 || c_api::capture_slot() >= 2 || canon)
    {
        enabled.store_plain::<u8>(1);
        count(&STATE.k1_enabled);
    } else if !own
        && enabled.load_plain::<u8>() != 0
        && STATE.k1_held.get() < 0
        && !(c_api::capture_slot() < 2 && seated_off_controls())
    {
        enabled.store_plain::<u8>(0);
        count(&STATE.k1_enabled);
    }
    // X4's "contexts requested" byte turned against an open edge, so that X4's refresh acts.
    if STATE.k1_held.get() > 0 && own && contexts_requested().load_plain::<u8>() != 0 {
        contexts_requested().store_plain::<u8>(0);
        count(&STATE.k1_turned);
    } else if STATE.k1_held.get() < 0 && !own && contexts_requested().load_plain::<u8>() == 0 {
        contexts_requested().store_plain::<u8>(1);
        count(&STATE.k1_turned);
    }
    // A client of slot 2..N: the refresh counts without the canonical player's eject (canon_lock).
    let share = at(player_controller::global::CONTROLS_DEACTIVATION_COUNT.rva);
    let was = share.load_plain::<u32>();
    let lock = c_api::capture_slot() >= 2 && was != 0 && canon_lock();
    if lock {
        share.store_plain::<u32>(was - 1);
        count(&STATE.k1_unlocked);
    }
    c_api::native_refresh(own);
    if lock {
        share.store_plain::<u32>(was);
    }
    keys_apply::manager(); // every client: the UI's manager follows this process's own player
    keys_apply::undock(); // every client: the UNDOCK key's context by this client's own player
    if c_api::capture_slot() < 2 {
        // client 1: the walking contexts are X4's own player's, X4's business
        if contexts_requested().load_plain::<u8>() != flight {
            count(&STATE.k1_fixed);
        }
        keys_apply::ui(); // ...the UI's half is put right after another slot's edge
        c_api::plan_canon(); // ...and its game plan (pilot_present)
        return;
    }
    if let Some(refresh) = STATE.fp_refresh.get() {
        let walks = own_walking() as i8; // C's (char) of the answer
        let count_word = at(walking_bank::global::SEAT_COUNT.rva);
        let was = count_word.load_plain::<u32>();
        let seat = walks != 0 && was != 0 && c_api::canon_seated() != 0;
        if seat {
            count_word.store_plain::<u32>(was - 1);
            count(&STATE.k1_unseated);
        }
        c_api::call_refresh(refresh, walks);
        if seat {
            count_word.store_plain::<u32>(was);
        }
    }
    if contexts_requested().load_plain::<u8>() != flight
        || at(walking_bank::global::CONTEXTS_REQUESTED.rva).load_plain::<u8>() != walking
    {
        count(&STATE.k1_fixed);
    }
    keys_apply::getup();
    keys_apply::ui();
}
