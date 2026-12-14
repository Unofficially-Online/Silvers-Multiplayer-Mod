//! Fast answers to the view and cache queries, with periodic checks against a full walk.
use x4::CText;

use super::c_api as c;
use super::types::{CACHE, CAMERA, CHECK_EVERY, ON, RENDER, VERIFY, VIEW_QUERY, WALK};

/// Verify every answer in verify mode and every 256th answer in ordinary use.
fn check(count: i64) -> bool {
    c::mode.get() == VERIFY || count % CHECK_EVERY == 0
}

/// Answer an active cache query only when explicitly enabled, counting these separately.
fn cache_present() -> u32 {
    if c::active.get() == 0 {
        return 0;
    }
    if check(c::count_yes()) {
        c::count_yes_compared();
        4
    } else {
        3
    }
}

/// Ask for a walk (0), skip it (1 or 3) or compare our answer with one (2 or 4).
pub fn quick(query: usize) -> u32 {
    c::count_question(query);
    let me = c::thread_id();
    if !matches!(c::mode.get(), ON | VERIFY)
        || c::installed.get() == 0
        || c::intact.get() == 0
        || me != c::ui_thread()
        || c::ready.get() != me
    {
        return 0;
    }
    if query == VIEW_QUERY {
        if c::depth(CAMERA) != 0 || c::depth(RENDER) != 0 || c::replay_installed() == 0 {
            return 0;
        }
    } else if c::depth(CACHE) != 0 {
        return cache_present();
    }
    if check(c::count_spared(query)) {
        c::count_comparison(query);
        2
    } else {
        1
    }
}

/// Record a disagreement and require walks for the remainder of this session.
pub fn compare(query: u32, walk: u32, flags: u32) {
    if walk != flags {
        c::fail();
        c::record_tick();
        c::record_query(query);
        c::record_walk(walk);
        c::record_flags(flags);
        c::mode.set(WALK);
        c::stage(CText::of(c"difference"));
    }
}
