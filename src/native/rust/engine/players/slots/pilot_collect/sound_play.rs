//! A handler's "collect_drop" sound (pkup_sound): on the client of the slot whose scope is open (slot 1 outside)
//! when the sound words are split (native_gate_local_audio on); otherwise as it came.
use x4::{Address, Ordering};

use super::c_api;
use super::state::STATE;

/// The sound start's arguments after the first three, passed on as they came.
#[derive(Clone, Copy)]
pub struct SoundRest(pub [u64; 12]);

/// Play it through X4's sound start, or drop it (0) when it belongs to another client's player.
pub fn sound(manager: Address, id: Address, emitter: Address, rest: SoundRest) -> u64 {
    let scope = c_api::scope_slot();
    let source = if scope != 0 { scope } else { 1 };
    if c_api::local_audio_on() && c_api::stats_active() && source != c_api::stats_slot() {
        STATE.counts.dropped.fetch_add(1, Ordering::SeqCst);
        return 0;
    }
    STATE.counts.played.fetch_add(1, Ordering::SeqCst);
    c_api::sound_call(manager, id, emitter, rest.0)
}
