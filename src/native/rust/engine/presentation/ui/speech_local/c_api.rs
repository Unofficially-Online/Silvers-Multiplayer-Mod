//! What the C unit sees of speech local while C code still reads it (tools/dev/rust_shell.py): the state under its
//! C names, the line hooks X4 calls through the slots' near page, the kept C part (c_kept.h: the near page's
//! writes and the line end's entry), and the neighbours: speak_timer, pilot_slots, pilot_stock, mission_owners,
//! input_feedback, the world's identity keys (all C).
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{Opaque, Volatile, row};
use x4::data::{entity_speak_data as speak, options, player};
use x4::{Address, CText, Component};

use super::state::{CutFn, NextFn, QueueFn, STATE};
use super::types::KIND_VOICE;
use super::types::{
    CHAIN, DURS, Duration, FEEDBACK_ROWS, KIND_CONV, KIND_CUE, KIND_READOUT, ROWS, RowEntry, SPEAKERS,
    STARTED, Speaker, Started,
};
use super::{
    answer_resolve, answer_set, cut_resolve, durations_log, lines_apply, lua_export, pins_verify,
    request_apply, rows_write, session_arm, speakers_find, speakers_write, status_write, subtitles_filter,
};

/// Slots 1..N (pilot_inputs' PILOT_SLOTS).
pub const SLOTS: u32 = 8;
/// The bytes of the cut walk's climb block (C: SPL_CUT_NEXT_SIZE).
pub const CUT_NEXT_BYTES: usize = 0x31;

/// X4's option getter (config, key, default) (C: spl_option_fn).
pub type OptionFn = extern "C" fn(Opaque, *const c_char, u8) -> u8;
/// X4's speaker of a player among its children (player, &entity) (C: spl_speaker_fn).
pub type SpeakerFn = extern "C" fn(Opaque, *mut Opaque) -> Opaque;

/// C's `accept_ui()`.
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// C's `spl_catching_up()` (the join's catch-up, or a test's).
pub fn catching_up() -> bool {
    catching_up_c() != 0
}

/// Slot `slot`'s player sits (pslots[slot].seated).
pub fn slot_seated(slot: u32) -> bool {
    slot_seated_c(slot) != 0
}

/// Slot `slot`'s player walks (pslots[slot].walking).
pub fn slot_walking(slot: u32) -> bool {
    slot_walking_c(slot) != 0
}

/// Slot `slot`'s ship (pslots[slot].ship).
pub fn slot_ship(slot: u32) -> Option<Component> {
    slot_ship_c(slot).component()
}

/// Slot 1's player, the canonical one (pslot_p1).
pub fn player1() -> Option<Component> {
    player1_c().component()
}

/// The speak timer's mute site to `mute`'s value by its CAS; false when it held neither.
pub fn mute_site_swap(mute: i32) -> bool {
    mute_site_swap_c(mute) != 0
}

/// The speak timer's mute site from muted back to X4's value by its CAS.
pub fn mute_site_unmute() -> bool {
    mute_site_unmute_c() != 0
}

/// The speak timer's mute site holds X4's value.
pub fn mute_site_is_original() -> bool {
    mute_site_is_original_c() != 0
}

/// The speak timer's failure: its stage and its failure count, which stops the session at the next tick.
pub fn speak_timer_failed(stage: CText) {
    speak_timer_stage_set(stage);
    speak_timer_failures_bump();
}

/// The speak timer is installed.
pub fn speak_timer_installed() -> bool {
    speak_timer_installed_c() != 0
}

/// The speak timer's sites are patched.
pub fn speak_timer_patched() -> bool {
    speak_timer_patched_c() != 0
}

/// The name of the cue whose script runs now, None outside one.
pub fn cue_name() -> Option<&'static [u8]> {
    cue_name_c().bytes()
}

/// The world's identity key of a runtime ID and its class (determinism/creation).
pub fn world_identity_key(runtime: u64, class: &mut u32) -> u64 {
    world_identity_key_c(runtime, class)
}

/// The request's trampoline on the slots' near page (X4's first instruction, then on at +5).
pub fn queue_trampoline() -> QueueFn {
    queue_trampoline_c().as_c_fn::<QueueFn>().expect("spl_queue trampoline")
}

/// X4's option getter.
pub fn option_getter() -> OptionFn {
    options::proposed::function::GET_BOOL.as_c_fn::<OptionFn>()
}

/// X4's speaker getter.
pub fn speaker_finder() -> SpeakerFn {
    player::proposed::function::FIND_SPEAKER.as_c_fn::<SpeakerFn>()
}

/// X4's SpeakNextLine.
pub fn next_function() -> NextFn {
    speak::function::SPEAK_NEXT_LINE.as_c_fn::<NextFn>()
}

/// X4's cut.
pub fn cut_function() -> CutFn {
    speak::proposed::function::CUT.as_c_fn::<CutFn>()
}

/// The option `key` through `get`.
pub fn option_get(get: OptionFn, config: Opaque, key: CText, fallback: u8) -> u8 {
    get(config, key.as_ptr(), fallback)
}

/// The speaker of `player` through `find`: the entity it writes (NULL when none).
pub fn speaker_find(find: SpeakerFn, player: Opaque) -> Opaque {
    let mut entity = Opaque::NULL;
    find(player, &raw mut entity);
    entity
}

/// The player the readout runs for (C: pnat_player()).
pub fn player_now() -> Opaque {
    player_now_c()
}

/// input_feedback's status part into `room` (C: ifb_status).
pub fn feedback_status(room: &mut [u8]) -> c_int {
    feedback_status_c(room.as_mut_ptr().cast::<c_char>(), room.len())
}

/// input_feedback's rows into `room` (C: ifb_rows_text).
pub fn feedback_rows_text(room: &mut [u8]) -> c_int {
    feedback_rows_text_c(room.as_mut_ptr().cast::<c_char>(), room.len())
}

/// The picker's pin at `base` (hash).
pub fn pick_hash_ok(base: Address) -> bool {
    pick_hash_ok_c(base) != 0
}

/// The picker's first five bytes at `base` are the running build's.
pub fn pick_head_ok(base: Address) -> bool {
    pick_head_ok_c(base) != 0
}

/// The cut's pin at `base`.
pub fn cut_hash_ok(base: Address) -> bool {
    cut_hash_ok_c(base) != 0
}

/// The cut walk's pin at `base`.
pub fn cut_walk_hash_ok(base: Address) -> bool {
    cut_walk_hash_ok_c(base) != 0
}

/// The cut walk climb's SHA text.
pub fn cut_next_sha() -> CText {
    cut_next_sha_c()
}

/// The first walk's pin at `base`.
pub fn first_walk_hash_ok(base: Address) -> bool {
    first_walk_hash_ok_c(base) != 0
}

/// The world's class of no identity key.
pub fn key_none() -> u32 {
    key_none_c()
}

/// The line hooks' install (kept C: spl_lines_install, once).
pub fn lines_install() {
    lines_install_c();
}

/// The line hooks' restore (kept C: spl_lines_restore).
pub fn lines_restore() {
    lines_restore_c();
}

/// A C pointer argument as an address.
fn address_of<T>(pointer: *const T) -> Address {
    Address::new(pointer as usize)
}

/// C's out buffer as bytes.
fn out_bytes<'a>(out: *mut c_char, capacity: usize) -> &'a mut [u8] {
    x4::ffi::slice_mut(out.cast::<u8>(), capacity)
}

/// The request hook's arguments gathered.
#[allow(clippy::too_many_arguments)]
fn request(
    data: Opaque,
    lines: Opaque,
    priority: c_int,
    interrupt: u8,
    recipient: Opaque,
    source: Opaque,
    flags: c_uint,
    text: Opaque,
) -> request_apply::Request {
    request_apply::Request { data, lines, priority, interrupt, recipient, source, flags, text }
}

x4::c_api! {
    module "presentation/ui/speech_local" prefix x4spl;
    state {
        spl_armed: c_int = STATE.answer.armed;
        spl_muted: c_int = STATE.answer.muted;
        spl_site_muted: c_int = STATE.answer.site_muted;
        spl_lazy: c_int = STATE.answer.lazy;
        spl_frames: u64 = STATE.answer.frames;
        spl_toggles: u64 = STATE.answer.toggles;
        spl_catchup: u64 = STATE.answer.catchup;
        spl_far: u64 = STATE.answer.far;
        spl_near: u64 = STATE.answer.near;
        spl_unknown: u64 = STATE.answer.unknown;
        spl_flips: u64 = STATE.answer.flips;
        spl_owner_depth: c_uint = STATE.answer.owner_depth;
        spl_owner_before: c_int = STATE.answer.owner_before;
        spl_owner_frames: u64 = STATE.answer.owner_frames;
        spl_owner_played: u64 = STATE.answer.owner_played;
        spl_owner_muted: u64 = STATE.answer.owner_muted;
        spl_stage: CText = STATE.answer.stage;
        spl_option_original: Option<extern "C" fn(Opaque, *const c_char, u8) -> u8> = STATE.lines.option_original;
        spl_speaker_original: Option<extern "C" fn(Opaque, *mut Opaque) -> Opaque> = STATE.lines.speaker_original;
        spl_next_original: Option<extern "C" fn(Opaque)> = STATE.lines.next_original;
        spl_player: Option<extern "C" fn() -> Opaque> = STATE.lines.player;
        spl_speakers: [Speaker; 24] = STATE.lines.speakers;
        spl_request_data: Opaque = STATE.lines.request_data;
        spl_request_owner: c_uint = STATE.lines.request_owner;
        spl_speaker_next: c_uint = STATE.lines.speaker_next;
        spl_lines_installed: c_int = STATE.lines.installed;
        spl_lines_tried: c_int = STATE.lines.tried;
        spl_queue_patched: [u8; 5] = STATE.lines.queue_patched;
        spl_queue_installed: c_int = STATE.lines.queue_installed;
        spl_queue_original: Option<extern "C" fn(Opaque, Opaque, c_int, u8, Opaque, Opaque, c_uint, Opaque) -> u8> = STATE.lines.queue_original;
        spl_option_patched: [u8; 5] = STATE.lines.option_patched;
        spl_next_patched: [[u8; 5]; 4] = STATE.lines.next_patched;
        spl_lines_noted: Volatile<i64> = STATE.lines.lines_noted;
        spl_lines_played: Volatile<i64> = STATE.lines.lines_played;
        spl_lines_muted: Volatile<i64> = STATE.lines.lines_muted;
        spl_cues_noted: Volatile<i64> = STATE.lines.cues_noted;
        spl_cues_cleared: Volatile<i64> = STATE.lines.cues_cleared;
        spl_convs_noted: Volatile<i64> = STATE.lines.convs_noted;
        spl_readout_off: c_int = STATE.lines.readout_off;
        spl_readout_asked: Volatile<i64> = STATE.lines.readout_asked;
        spl_readout_off_count: Volatile<i64> = STATE.lines.readout_off_count;
        spl_voices_noted: Volatile<i64> = STATE.lines.voices_noted;
        spl_input_owner: c_uint = STATE.lines.input_owner;
        spl_pick_patched: [u8; 5] = STATE.subtitles.pick_patched;
        spl_pick_installed: c_int = STATE.subtitles.pick_installed;
        spl_pick_hidden: Volatile<i64> = STATE.subtitles.pick_hidden;
        spl_started: [Started; 256] = STATE.subtitles.started;
        spl_rows: [RowEntry; 64] = STATE.rows.ring;
        spl_rows_written: c_uint = STATE.rows.written;
        spl_rows_read: c_uint = STATE.rows.read;
        spl_cut_original: Option<extern "C" fn(Opaque, c_int) -> u8> = STATE.cuts.cut_original;
        spl_cut_begin: Address = STATE.cuts.cut_begin;
        spl_cut_end: Address = STATE.cuts.cut_end;
        spl_cut_patched: [u8; 5] = STATE.cuts.cut_patched;
        spl_cut_installed: c_int = STATE.cuts.cut_installed;
        spl_cut_calls: Volatile<i64> = STATE.cuts.cut_calls;
        spl_cut_ended: Volatile<i64> = STATE.cuts.cut_ended;
        spl_cut_none: Volatile<i64> = STATE.cuts.cut_none;
        spl_cut_plain: Volatile<i64> = STATE.cuts.cut_plain;
        spl_first_patched: [u8; 5] = STATE.cuts.first_patched;
        spl_first_installed: c_int = STATE.cuts.first_installed;
        spl_first_same_n: Volatile<i64> = STATE.cuts.first_same;
        spl_first_other: Volatile<i64> = STATE.cuts.first_other;
        spl_first_plain: Volatile<i64> = STATE.cuts.first_plain;
        spl_finish_patched: [u8; 5] = STATE.cuts.finish_patched;
        spl_finish_installed: c_int = STATE.cuts.finish_installed;
        spl_finish_original: Option<extern "C" fn(Opaque, u8)> = STATE.cuts.finish_original;
        spl_finish_calls: Volatile<i64> = STATE.cuts.finish_calls;
        spl_dur_changes: Volatile<i64> = STATE.cuts.duration_changes;
        spl_durs: [Duration; 64] = STATE.cuts.durations;
    }
    functions {
        fn spl_sector_of(object: Opaque) -> Opaque = Opaque::of_value(
            answer_resolve::sector_of(Address::new(object.value()).component()).map_or(0, |c| Address::of(c).value()));
        fn spl_site(mute: c_int) -> c_int = x4::c::flag(answer_set::site(mute));
        fn spl_set(mute: c_int) -> c_int = x4::c::flag(answer_set::set(mute));
        fn spl_owner_enter(k: c_uint) = answer_set::owner_enter(k);
        fn spl_owner_leave() = answer_set::owner_leave();
        fn spl_started_note(data: *const c_void, muted: c_int) = subtitles_filter::started_note(address_of(data), muted != 0);
        fn spl_pick_in(begin: Address, end: Address, filter: c_int) -> Opaque =
            Opaque::of_value(subtitles_filter::pick_in(begin, end, filter != 0).value());
        #[hook] fn spl_pick() -> Opaque = Opaque::of_value(subtitles_filter::pick().value());
        fn spl_pick_pins(base: *const u8) -> c_int = x4::c::flag(pins_verify::pick(address_of(base)));
        fn spl_row(kind: c_uint, data: Opaque, lines: Opaque, owner: c_uint, muted: c_int) -> c_uint =
            rows_write::row(kind, Address::new(data.value()), Address::new(lines.value()), owner, muted);
        fn spl_rows_text(out: *mut c_char, capacity: usize) -> c_int = rows_write::rows_text(out_bytes(out, capacity));
        fn spl_speaker_note(id: u64, owner: c_uint, kind: c_uint) = speakers_write::speaker_note(id, owner, kind);
        fn spl_conv_note(id: u64, slot: c_uint) = speakers_write::conv_note(id, slot);
        fn spl_queue_note(data: Opaque) = speakers_write::queue_note(Address::new(data.value()));
        fn spl_speaker_owner(data: Opaque) -> c_uint = speakers_find::speaker_owner(Address::new(data.value()));
        fn spl_speaker_voice(data: Opaque) -> c_uint = speakers_find::speaker_voice(Address::new(data.value()));
        fn spl_request_slot() -> c_uint = speakers_find::request_slot();
        #[hook] fn spl_queue(data: Opaque, lines: Opaque, priority: c_int, interrupt: u8, recipient: Opaque, source: Opaque, flags: c_uint, text: Opaque) -> u8 =
            request_apply::queue(request(data, lines, priority, interrupt, recipient, source, flags, text));
        #[hook] fn spl_option(config: Opaque, key: *const c_char, fallback: u8) -> u8 =
            request_apply::option(config, CText::from_c(key), fallback);
        fn spl_cut_pins(base: *const u8) -> c_int = x4::c::flag(pins_verify::cut(address_of(base)));
        #[hook] fn spl_cut(first: Opaque, priority: c_int) -> u8 = cut_resolve::cut(first, priority);
        fn spl_first_pins(base: *const u8) -> c_int = x4::c::flag(pins_verify::first(address_of(base)));
        #[hook] fn spl_first_same(sd: *const u8) -> u8 = cut_resolve::first_same(address_of(sd));
        #[hook] fn spl_next(data: Opaque) = lines_apply::next(data);
        fn spl_dur_scan(begin: Address, end: Address) = durations_log::scan(begin, end);
        fn spl_arm() -> c_int = x4::c::flag(session_arm::arm());
        fn spl_frame() -> c_int = session_arm::frame();
        fn spl_restore() = session_arm::restore();
        fn spl_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
    }
    lua {
        lua_speech_local = lua_export::speech_local;
        lua_speech_conv_note = lua_export::speech_conv_note;
        lua_speech_local_frame = lua_export::speech_local_frame;
        lua_speech_local_status = lua_export::speech_local_status;
        lua_speech_local_rows = lua_export::speech_local_rows;
    }
    imports {
        fn own_slot() -> u32 = "stats.slot";
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn catching_up_c() -> c_int = "spl_catching_up()";
        fn slot_seated_c(slot: u32) -> c_int = "pslots[slot].seated";
        fn slot_walking_c(slot: u32) -> c_int = "pslots[slot].walking";
        fn slot_ship_c(slot: u32) -> Address = "(unsigned char *)pslots[slot].ship";
        fn player1_c() -> Address = "pslot_p1";
        fn scope_slot() -> u32 = "pstk_scope_slot";
        fn line_enter(owner: u32, manager: *mut Address, was: *mut Address, set: *mut Address) -> c_int =
            "mdv_line_enter(owner, manager, was, set)";
        fn line_leave(manager: Address, was: Address, set: Address) = "mdv_line_leave(manager, was, set)";
        fn cue_slot() -> u32 = "mpp_show_slot()";
        fn conversation_owner() -> u32 = "cvo_owner_now()";
        fn present_slot() -> u32 = "mpp_present_slot()";
        fn world_frame() -> c_int = "script_rng_current && script_rng_current->id.kind == SCRIPT_RNG_MD";
        fn mute_site_swap_c(mute: c_int) -> c_int = "speak_site_swap(SPEAK_MUTE_SITE, mute ? SPEAK_MUTE_ORIGINAL : SPEAK_MUTE_PATCHED, mute ? SPEAK_MUTE_PATCHED : SPEAK_MUTE_ORIGINAL)";
        fn mute_site_unmute_c() -> c_int = "speak_site_swap(SPEAK_MUTE_SITE, SPEAK_MUTE_PATCHED, SPEAK_MUTE_ORIGINAL)";
        fn mute_site_is_original_c() -> c_int = "speak_mute_site() == SPEAK_MUTE_ORIGINAL";
        fn mute_site() -> u32 = "speak_mute_site()";
        fn speak_timer_stage_set(stage: CText) = "(speak_timer_stage = stage)";
        fn speak_timer_failures_bump() = "InterlockedIncrement64(&speak_timer_failures)";
        fn speak_timer_installed_c() -> c_int = "speak_timer_installed";
        fn speak_timer_patched_c() -> c_int = "speak_timer_patched";
        fn world_identity_key_c(runtime: u64, class: &mut c_uint) -> u64 = "world_identity_key(runtime, class)";
        fn key_none_c() -> c_uint = "WORLD_KEY_NONE";
        fn cue_name_c() -> CText = "(script_rng_current ? (const char *)script_rng_current->id.name : NULL)";
        fn player_now_c() -> Opaque = "(void *)pnat_player()";
        fn queue_trampoline_c() -> Address = "pslot_page + SPL_QUEUE_TRAMPOLINE";
        fn lines_install_c() = "spl_lines_install()";
        fn lines_restore_c() = "spl_lines_restore()";
        fn feedback_status_c(out: *mut c_char, capacity: usize) -> c_int = "ifb_status(out, capacity)";
        fn feedback_rows_text_c(out: *mut c_char, capacity: usize) -> c_int = "ifb_rows_text(out, capacity)";
        fn pick_hash_ok_c(base: Address) -> c_int = "hash_ok(X4B(base, SPL_PICK), SPL_PICK_SIZE, SPL_PICK_SHA)";
        fn pick_head_ok_c(base: Address) -> c_int = "!memcmp(X4B(base, SPL_PICK), spl_pick_head, 5)";
        fn cut_hash_ok_c(base: Address) -> c_int = "hash_ok(X4B(base, SPL_CUT), SPL_CUT_SIZE, SPL_CUT_SHA)";
        fn cut_walk_hash_ok_c(base: Address) -> c_int = "hash_ok(X4B(base, SPL_CUT_WALK), SPL_CUT_WALK_SIZE, SPL_CUT_WALK_SHA)";
        fn cut_next_sha_c() -> CText = "SPL_CUT_NEXT_SHA";
        fn first_walk_hash_ok_c(base: Address) -> c_int = "hash_ok(X4B(base, SPL_FIRST_WALK), SPL_FIRST_WALK_SIZE, SPL_FIRST_WALK_SHA)";
    }
    constants {
        PILOT_SLOTS = SLOTS;
        IFB_ROWS = FEEDBACK_ROWS;
        SPL_SPEAKERS = SPEAKERS;
        SPL_KIND_READOUT = KIND_READOUT;
        SPL_KIND_CUE = KIND_CUE;
        SPL_KIND_CONV = KIND_CONV;
        SPL_KIND_VOICE = KIND_VOICE;
        SPL_STARTED = STARTED;
        SPL_ROWS = ROWS;
        SPL_CHAIN = CHAIN;
        SPL_DURS = DURS;
        SPL_CUT_NEXT_SIZE = CUT_NEXT_BYTES;
        SPL_PICK_BEGIN = speak::global::SET_FIRST.rva;
        SPL_PICK_END = speak::global::SET.rva;
        SPL_CUT = speak::proposed::function::CUT.rva;
        SPL_CUT_SITE = speak::proposed::site::REQUEST_CUT_CALL_SITE.rva;
        SPL_CUT_NEXT = speak::proposed::REQUEST_CUT_NEXT_BLOCK;
        SPL_NEXT = speak::function::SPEAK_NEXT_LINE.rva;
        SPL_OPTION = options::proposed::function::GET_BOOL.rva;
        SPL_SPEAKER = player::proposed::function::FIND_SPEAKER.rva;
    }
    layouts {
        type spl_speaker_entry = Speaker { id: id, owner: owner, kind: kind, voice: voice };
        type spl_started_entry = Started { data: data, muted: muted };
        type spl_row_entry = RowEntry {
            tick: tick, speaker: speaker, first: first, chosen: chosen, start: start, duration: duration,
            offset: offset, line: line, chain: chain, kind: kind, count: count, owner: owner, scope: scope,
            muted: muted, all: all, same: same, variant: variant, state: state, result: result, cue: cue
        };
        type spl_dur_entry = Duration { data: data, start: start, duration: duration };
    }
    c_includes {
        "presentation/ui/speech_local/c_kept.h";
    }
}
