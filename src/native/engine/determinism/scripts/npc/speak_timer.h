/* Speak timer: an NPC speech line ends on its text timer, never on the local sound.
 * A line with a voice sound ended when that PC's audio said so, which woke MD cues on different frames on two
 * PCs. The jump to the sound's path becomes two nops, so every line ends at start + text duration on the game
 * ticker; the sound still plays. A second site keeps a lipsync's length from replacing the duration.
 * Turn on: native_gate_speak_timer (on in every session); a changed site or pin stops the gate (reason 139).
 * With native_gate_speech_language, the line length comes from a shared English code point count.
 * History: docs/native/history/speak_timer.md */

#ifndef X4MP_RUST_SPEAK_TIMER /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/npc/lua/speak_timer_lua.h.
 *   speak_timer_arm()       the probe, before the first step (a loading-UI reload arms again)
 *   speak_timer_check()     every gate tick: sites and pins unchanged, else stop 139
 *   speak_timer_owned()     every gate tick: the timer site is still ours
 *   speak_timer_restore()   at the stop: X4's bytes back by compare-and-swap
 *   speak_timer_status()    the SPEAK_TIMER status row
 *   speak_timer_sites[]     presentation/ui/speech_local.h: its re-pointed calls inside the pinned ranges */

/* ---- Sites ---- */

#include "determinism/scripts/npc/speak_timer/types.h"
static int speak_timer_installed, speak_timer_restored, speak_timer_patched, speak_lipsync_patched;
static volatile LONG64 speak_timer_failures;
static const char *speak_timer_stage = "idle";
/* Only the exact duration call registered by speech_language can be normalized in the block. */
static speak_timer_site_t speak_duration_site;

/* ---- Pins ---- */

/* SpeakNextLine's block, with the timer and mute sites read as X4's own bytes. */
static int speak_timer_block_ok(void) {
    unsigned char copy[SPEAK_TIMER_BLOCK_SIZE];
    uint16_t site;
    if (!read_local(X4P(SPEAK_TIMER_BLOCK), copy, sizeof(copy))) {
        return 0;
    }
    if (speak_duration_site.on) {
        unsigned char *at = copy + (SPEAK_DURATION_SITE - SPEAK_TIMER_BLOCK);
        if (memcmp(at, speak_duration_site.patched, 5)) {
            return 0;
        }
        memcpy(at, speak_duration_site.original, 5);
    }
    memcpy(&site, copy + (SPEAK_TIMER_SITE - SPEAK_TIMER_BLOCK), 2);
    if (site != SPEAK_TIMER_ORIGINAL && site != SPEAK_TIMER_PATCHED) {
        return 0;
    }
    site = SPEAK_TIMER_ORIGINAL;
    memcpy(copy + (SPEAK_TIMER_SITE - SPEAK_TIMER_BLOCK), &site, 2);
    memcpy(&site, copy + (SPEAK_MUTE_SITE - SPEAK_TIMER_BLOCK), 2);
    if (site != SPEAK_MUTE_ORIGINAL && site != SPEAK_MUTE_PATCHED) {
        return 0;
    }
    site = SPEAK_MUTE_ORIGINAL;
    memcpy(copy + (SPEAK_MUTE_SITE - SPEAK_TIMER_BLOCK), &site, 2);
    return hash_ok(copy, sizeof(copy), SPEAK_TIMER_BLOCK_SHA);
}
static speak_timer_site_t speak_timer_sites[SPEAK_TIMER_SITES];
static int speak_timer_range_ok(unsigned rva, unsigned size, const char *sha) {
    unsigned char copy[0x600];
    if (size > sizeof(copy) || !read_local(X4P(rva), copy, size)) {
        return 0;
    }
    for (unsigned i = 0; i < SPEAK_TIMER_SITES; i++) {
        const unsigned at = speak_timer_sites[i].rva;
        if (speak_timer_sites[i].on && at >= rva && at + 5u <= rva + size &&
            !memcmp(copy + (at - rva), speak_timer_sites[i].patched, 5)) {
            memcpy(copy + (at - rva), speak_timer_sites[i].original, 5);
        }
    }
    return hash_ok(copy, size, sha);
}
/* The lipsync block, with its site read as X4's own bytes. */
static int speak_lipsync_block_ok(void) {
    unsigned char copy[SPEAK_LIPSYNC_BLOCK_SIZE];
    uint16_t site;
    if (!read_local(X4P(SPEAK_LIPSYNC_BLOCK), copy, sizeof(copy))) {
        return 0;
    }
    memcpy(&site, copy + (SPEAK_LIPSYNC_SITE - SPEAK_LIPSYNC_BLOCK), 2);
    if (site != SPEAK_LIPSYNC_ORIGINAL && site != SPEAK_LIPSYNC_PATCHED) {
        return 0;
    }
    site = SPEAK_LIPSYNC_ORIGINAL;
    memcpy(copy + (SPEAK_LIPSYNC_SITE - SPEAK_LIPSYNC_BLOCK), &site, 2);
    return hash_ok(copy, sizeof(copy), SPEAK_LIPSYNC_BLOCK_SHA);
}
/* Both blocks; the ticker and OnSpeakFinished without the words others patch; the duration function. */
static int speak_timer_pins(void) {
    return speak_timer_block_ok() && speak_lipsync_block_ok() &&
           speak_timer_range_ok(0x563d30u, 0x150u,
                                "ed172734d9e208e4362f3ace721a011af63837b3c9a5ee6e34090fd2994b663c") &&
           speak_timer_range_ok(0x563e90u, 0x120u,
                                "6f0439b83aa9f3e49fb13aa9f9d95a8addcbe2da5e5abec96cb851fe4b67e9bb") &&
           speak_timer_range_ok(0x563fc0u, 0x383u,
                                "b1adad699b2f404f4143a80a1c78c96a20767d62515294a19861fc8e2c3dae79") &&
           speak_timer_range_ok(0x5625a0u, 0x523u,
                                "2d2a5cc8133bdd0e89c19a847d072d1b1894dddc66493137a82c18faaffa2c7a") &&
           hash_ok(X4P(0x1263650u), 0xc3u,
                   "f7cf46737b50cff9608a6a90e7fb2c4a68f92cf75da5d95c5ece5863be8ff04e");
}

/* ---- Arm, check, restore ---- */

static uint16_t speak_timer_site(void) {
    uint16_t v = 0;
    read_local(X4P(SPEAK_TIMER_SITE), &v, 2);
    return v;
}
static int speak_site_swap(uint32_t at, uint16_t expected, uint16_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(at), 2, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint16_t actual = (uint16_t)InterlockedCompareExchange16((volatile SHORT *)(X4P(at)), (SHORT)value,
                                                             (SHORT)expected);
    VirtualProtect(X4P(at), 2, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(at), 2);
    return actual == expected;
}
static int speak_timer_swap(uint16_t expected, uint16_t value) {
    return speak_site_swap(SPEAK_TIMER_SITE, expected, value);
}
static uint16_t speak_mute_site(void) {
    uint16_t v = 0;
    read_local(X4P(SPEAK_MUTE_SITE), &v, 2);
    return v;
}
static uint16_t speak_lipsync_site(void) {
    uint16_t v = 0;
    read_local(X4P(SPEAK_LIPSYNC_SITE), &v, 2);
    return v;
}
static int speak_timer_arm(void) {
    if (speak_timer_installed) {
        return stats.active != 0; /* Identical rerun after a loading-UI reload. */
    }
    if (!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (GetModuleHandleW(L"x4lan_fixedtick_64.dll")) {
        speak_timer_stage = "foreign_module";
        return 0;
    }
    if (!speak_timer_pins()) {
        speak_timer_stage = "pins";
        return 0;
    }
    if (speak_timer_site() != SPEAK_TIMER_ORIGINAL) {
        speak_timer_stage = "site";
        return 0;
    }
    if (speak_lipsync_site() != SPEAK_LIPSYNC_ORIGINAL) {
        speak_timer_stage = "lipsync_site";
        return 0;
    }
    if (!speak_timer_swap(SPEAK_TIMER_ORIGINAL, SPEAK_TIMER_PATCHED)) {
        speak_timer_stage = "cas";
        return 0;
    }
    if (!speak_site_swap(SPEAK_LIPSYNC_SITE, SPEAK_LIPSYNC_ORIGINAL, SPEAK_LIPSYNC_PATCHED)) {
        (void)speak_timer_swap(SPEAK_TIMER_PATCHED, SPEAK_TIMER_ORIGINAL);
        speak_timer_stage = "lipsync_cas";
        return 0;
    }
    speak_lipsync_patched = 1;
    speak_timer_patched = 1;
    speak_timer_restored = 0;
    speak_timer_installed = 1;
    speak_timer_stage = "armed";
    return 1;
}
/* Main-thread tick check. */
static int speak_timer_check(void) {
    if (InterlockedCompareExchange64(&speak_timer_failures, 0, 0)) {
        return 0;
    }
    const char *why =
            speak_timer_site() != SPEAK_TIMER_PATCHED                                ? "site_changed"
            : speak_lipsync_patched && speak_lipsync_site() != SPEAK_LIPSYNC_PATCHED ? "lipsync_changed"
            : speak_duration_site.on && !speak_duration_matches(speak_duration_site.patched) ? "duration_site"
            : !speak_timer_pins()                                                            ? "block_changed"
                                                                                             : NULL;
    if (why) {
        speak_timer_stage = why;
        InterlockedIncrement64(&speak_timer_failures);
        return 0;
    }
    return 1;
}
static int speak_timer_owned(void) {
    return !speak_timer_patched || speak_timer_site() == SPEAK_TIMER_PATCHED;
}
static void speak_timer_restore(void) {
    if (!speak_timer_installed) {
        return;
    }
    if (speak_lipsync_patched) {
        if (!speak_site_swap(SPEAK_LIPSYNC_SITE, SPEAK_LIPSYNC_PATCHED, SPEAK_LIPSYNC_ORIGINAL)) {
            return; /* a foreign value stays */
        }
        speak_lipsync_patched = 0;
    }
    if (speak_timer_patched) {
        if (!speak_timer_swap(SPEAK_TIMER_PATCHED, SPEAK_TIMER_ORIGINAL)) {
            return; /* a foreign value stays */
        }
        speak_timer_patched = 0;
    }
    speak_timer_restored = 1;
    speak_timer_installed = 0;
}

/* ---- Status ---- */

static int speak_timer_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", speak_timer_installed);
    status_hex_digits(&row, "site", speak_timer_site(), 4);
    status_int(&row, "restored", speak_timer_restored);
    status_text(&row, "stage", speak_timer_stage);
    status_i64(&row, "failures", speak_timer_failures);
    status_hex_digits(&row, "lipsync", speak_lipsync_site(), 4);
    return status_end(&row);
}
#else
#include "determinism/scripts/npc/speak_timer/rust.h"
#endif
