//! Arming before the first tick, the step's frame (the line hooks' install once, the duration scan, the step's
//! answer) and the stop (the site back before the speak timer's own restore; a foreign value stays).
use core::sync::atomic::Ordering;

use x4::data::entity_speak_data as speak;
use x4::{CText, image};

use super::answer_resolve::want;
use super::answer_set::{set, site};
use super::c_api;
use super::durations_log::scan;
use super::state::STATE;

/// gate.speech_local(): before the first tick, after the speak timer; an identical rerun after a UI reload
/// answers 1 (C: spl_arm).
pub fn arm() -> bool {
    let answer = &STATE.answer;
    let lines = &STATE.lines;
    if answer.armed.get() != 0 {
        return x4::gate::active();
    }
    if !x4::gate::active()
        || !x4::gate::on_frame_thread()
        || !c_api::speak_timer_installed()
        || !c_api::speak_timer_patched()
    {
        answer.stage.set(CText::of(c"refused"));
        return false;
    }
    if !c_api::mute_site_is_original() {
        answer.stage.set(CText::of(c"site"));
        return false;
    }
    for counter in [
        &answer.frames,
        &answer.toggles,
        &answer.catchup,
        &answer.far,
        &answer.near,
        &answer.unknown,
        &answer.flips,
    ] {
        counter.set(0);
    }
    answer.muted.set(0);
    answer.site_muted.set(0);
    answer.lazy.set(0);
    answer.armed.set(1);
    answer.stage.set(CText::of(c"armed"));
    answer.owner_depth.set(0);
    answer.owner_before.set(0);
    answer.owner_frames.set(0);
    answer.owner_played.set(0);
    answer.owner_muted.set(0);
    lines.tried.set(0);
    lines.speaker_next.set(0);
    for speaker in &lines.speakers {
        speaker.id.set(0);
        speaker.owner.set(0);
        speaker.kind.set(0);
        speaker.voice.set(0);
    }
    lines.cues_noted.store(0, Ordering::SeqCst);
    lines.cues_cleared.store(0, Ordering::SeqCst);
    lines.convs_noted.store(0, Ordering::SeqCst);
    lines.readout_asked.store(0, Ordering::SeqCst);
    lines.readout_off_count.store(0, Ordering::SeqCst);
    lines.voices_noted.store(0, Ordering::SeqCst);
    true
}

/// gate.speech_local_frame(): once per step, in the probe's frame; the state (1 muted) (C: spl_frame).
pub fn frame() -> i32 {
    let answer = &STATE.answer;
    if answer.armed.get() == 0 || !x4::gate::active() {
        return 0;
    }
    answer.frames.bump();
    c_api::lines_install(); // once, when the slots' near page is there
    if STATE.lines.installed.get() != 0 {
        scan(image::load_global(&speak::global::SET_FIRST), image::address(speak::global::SET.rva)); // rows only
    }
    let wanted = want();
    if wanted >= 0 {
        if answer.owner_depth.get() != 0 {
            answer.owner_before.set(wanted); // never inside an owned frame in the probe's frame; kept right if it were
        } else {
            set(wanted);
        }
    }
    if answer.lazy.get() != 0 && answer.owner_depth.get() == 0 {
        site(answer.muted.get()); // the step's answer on the site between the steps
    }
    answer.muted.get()
}

/// Stop: the line hooks out, the site back before the speak timer's own restore (C: spl_restore).
pub fn restore() {
    let answer = &STATE.answer;
    c_api::lines_restore();
    if answer.armed.get() == 0 {
        return;
    }
    if answer.site_muted.get() != 0 && c_api::mute_site_unmute() {
        answer.site_muted.set(0);
    }
    if answer.site_muted.get() == 0 {
        answer.muted.set(0);
    }
    answer.lazy.set(0);
    answer.armed.set(0);
    answer.owner_depth.set(0);
    answer.stage.set(CText::of(c"restored"));
}
