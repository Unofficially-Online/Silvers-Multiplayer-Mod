//! What the C unit sees of Speak timer while C code still reads it (tools/dev/rust_shell.py).
use x4::CText;
use x4::c::{Volatile, c_char, c_int};

use super::state::STATE;
use super::types::{
    LIPSYNC_ORIGINAL, LIPSYNC_PATCHED, LIPSYNC_SITE, MUTE_ORIGINAL, MUTE_PATCHED, MUTE_SITE, SITES,
    SiteRecord, TIMER_ORIGINAL, TIMER_PATCHED, TIMER_SITE,
};
use super::{
    duration, lua_export, pins_verify, sites_arm, sites_read, sites_restore, sites_verify, sites_write,
    status_write,
};

/// C's SPEAK_TIMER_SITES by its C name (an array length).
const SPEAK_TIMER_SITES: usize = SITES;

x4::c_api! {
    module "determinism/scripts/npc/speak_timer" prefix x4spt;
    state {
        speak_timer_installed: c_int = STATE.installed;
        speak_timer_restored: c_int = STATE.restored;
        speak_timer_patched: c_int = STATE.patched;
        speak_lipsync_patched: c_int = STATE.lipsync_patched;
        speak_timer_failures: Volatile<i64> = STATE.failures;
        speak_timer_stage: CText = STATE.stage;
        speak_timer_sites: [SiteRecord; SPEAK_TIMER_SITES] = STATE.sites;
        speak_duration_site: SiteRecord = STATE.duration;
    }
    functions {
        fn speak_timer_block_ok() -> c_int = c_int::from(pins_verify::timer_block_verify());
        fn speak_duration_search(page: u32, line: u32, count: u32) -> u32 =
            duration::search(page, line, count);
        fn speak_duration_seconds(points: u32) -> f64 = duration::seconds(points);
        fn speak_timer_pins() -> c_int = c_int::from(pins_verify::pins_verify());
        fn speak_timer_site() -> u16 = sites_read::timer_read();
        fn speak_mute_site() -> u16 = sites_read::mute_read();
        fn speak_lipsync_site() -> u16 = sites_read::lipsync_read();
        fn speak_site_swap(at: u32, expected: u16, value: u16) -> c_int =
            c_int::from(sites_write::site_write(at, expected, value));
        fn speak_timer_swap(expected: u16, value: u16) -> c_int =
            c_int::from(sites_write::timer_write(expected, value));
        fn speak_timer_arm() -> c_int = c_int::from(sites_arm::arm());
        fn speak_timer_check() -> c_int = c_int::from(sites_verify::check());
        fn speak_timer_owned() -> c_int = c_int::from(sites_verify::owned());
        fn speak_timer_restore() = sites_restore::restore();
        fn speak_timer_status(out: *mut c_char, capacity: usize) -> c_int =
            x4::c::row(out, capacity, status_write::status_write);
    }
    lua {
        lua_speak_timer = lua_export::speak_timer;
        lua_speak_timer_status = lua_export::speak_timer_status;
    }
    imports {
        fn duration_rva() -> u32 = "SPEAK_DURATION_SITE";
        fn speech_line_key(i: u32) -> u64 = "slang_key(i)";
    }
    constants {
        SPEAK_TIMER_SITE = TIMER_SITE;
        SPEAK_TIMER_ORIGINAL = TIMER_ORIGINAL;
        SPEAK_TIMER_PATCHED = TIMER_PATCHED;
        SPEAK_MUTE_SITE = MUTE_SITE;
        SPEAK_MUTE_ORIGINAL = MUTE_ORIGINAL;
        SPEAK_MUTE_PATCHED = MUTE_PATCHED;
        SPEAK_LIPSYNC_SITE = LIPSYNC_SITE;
        SPEAK_LIPSYNC_ORIGINAL = LIPSYNC_ORIGINAL;
        SPEAK_LIPSYNC_PATCHED = LIPSYNC_PATCHED;
        SPEAK_TIMER_SITES = SITES;
    }
    layouts {
        type speak_timer_site_t = SiteRecord { rva: rva, original: original, patched: patched, on: on };
    }
}
