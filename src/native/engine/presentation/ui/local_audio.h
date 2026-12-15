/* Local audio: each player hears the music, region ambience and pick-up sound of its own place and ship.
 * X4 has one music system per PC and plays the collect sound for its own player, so all heard player 1's.
 * Music calls from X4's player code reach the music system only on the client of the player they are about;
 * players 2..N also get their own space music and their own pick-up sound on their own client.
 * Turn on: native_gate_local_audio (on in every session; needs the sound and presentation RNG words split).
 * Limits: no fight-music edges for players 2..N yet; stop reason 256 when a patched site changes.
 * History: docs/native/history/local_audio.md */

#ifndef X4MP_RUST_LOCAL_AUDIO /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c; the Lua surface is presentation/ui/lua/local_audio_lua.h).
 *   laud_arm()                    gate.local_audio(1): before the first tick (frame thread); a rerun: on
 *   laud_check()                  every gate frame: a lost site stops the gate with LAUD_STOP_REASON
 *   laud_frame()                  every gate frame, before X4's frame: a slot 2..N's space music
 *   laud_restore()                at the stop
 *   laud_status(out, capacity)    gate.local_audio_status: the LOCAL_AUDIO row
 *   laud_music_entry(...)         called by X4: every music call, any thread
 *   laud_collect_sound(...), laud_collect_take(drop, collector)
 *                                 called by X4: Collectable::vfunc539's two calls (simulation thread) */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_local_audio   default on. A fault in the space-music walk ends it on this client only. */

#include "presentation/ui/local_audio/types.h"

/* ---- State ---- */

/* The hook: the frame thread at arming and restore. */
static int laud_on, laud_installed;
static const char *laud_why = "-";
static unsigned char *laud_page;
static unsigned char laud_music_patched[5], laud_sound_original[5], laud_sound_patched[5],
        laud_take_patched[6];
static uint64_t laud_last; /* the space music this client's own slot was last given (frame thread) */
static int laud_walk_off; /* a fault in the walk: no more walks on this client */
/* Counters: music calls on any thread, the walk on the frame thread, the collect calls on the simulation
 * thread. */
static volatile LONG64 laud_calls, laud_own, laud_dropped, laud_other, laud_spaces, laud_walk_faults;
static struct {
    volatile LONG64 p1, dropped, own;
} laud_collect_counts;
#define laud_collect_p1 laud_collect_counts.p1
#define laud_collect_dropped laud_collect_counts.dropped
#define laud_collect_own laud_collect_counts.own
static laud_fns laud_fn; /* X4's functions (laud_pins), or a test's */
static unsigned (*laud_thread_test)(void); /* tests: 1 on the frame thread */
static int laud_frame_thread(void) {
    return laud_thread_test ? (int)laud_thread_test() : GetCurrentThreadId() == ui_thread;
}

/* ---- Pins ---- */

/* The collect sound's id: X4's FNV over "collect_drop" (64-bit products, FNV-1 32-bit constants, as X4 does).
 */
static uint64_t laud_collect_id(void) {
    static const char name[] = "collect_drop";
    uint64_t h = LAUD_EMPTY;
    for (unsigned i = 0; name[i]; i++) {
        h = (h * 0x1000193ull) ^ (uint64_t)(int64_t)(signed char)name[i];
    }
    return h;
}
#include "presentation/ui/local_audio/c_kept_pin.h" /* the call pin: reads X4's code */
#include "presentation/ui/local_audio/alert_state.h"

static int laud_pins(void) {
    if (!hash_ok(X4P(LAUD_MUSIC), LAUD_MUSIC_SIZE, LAUD_MUSIC_SHA) ||
        memcmp(X4P(LAUD_MUSIC), laud_music_head, 5) || (LAUD_MUSIC & 15u)) {
        pin_failed_rva = LAUD_MUSIC;
        return 0;
    }
    for (unsigned i = 0; i < LAUD_PLAYER_SITES; i++) {
        if (!laud_call_pin(laud_player_sites[i], LAUD_MUSIC)) {
            pin_failed_rva = laud_player_sites[i];
            return 0;
        }
    }
    if (!hash_ok(X4P(LAUD_COLLECT), LAUD_COLLECT_SIZE, LAUD_COLLECT_SHA) ||
        !laud_call_pin(LAUD_COLLECT_SOUND + 5u, LAUD_SOUND) ||
        memcmp(X4P(LAUD_COLLECT_TAKE), laud_take_call, 6)) {
        pin_failed_rva = LAUD_COLLECT;
        return 0;
    }
    if (!hash_ok(X4P(LAUD_SPACE_DATA), LAUD_SPACE_DATA_SIZE, LAUD_SPACE_DATA_SHA)) {
        pin_failed_rva = LAUD_SPACE_DATA;
        return 0;
    }
    if (!hash_ok(X4P(LAUD_PLAYER_SHIP), LAUD_PLAYER_SHIP_SIZE, LAUD_PLAYER_SHIP_SHA)) {
        pin_failed_rva = LAUD_PLAYER_SHIP;
        return 0;
    }
    if (!hash_ok(X4P(PRES_SOURCE), PRES_SOURCE_SIZE, PRES_SOURCE_SHA) ||
        memcmp(X4P(LAUD_COLLECT_NAME), "collect_drop", 13)) {
        pin_failed_rva = LAUD_SOUND;
        return 0;
    }
    /* every site inside one 16-byte block (one compare-and-swap each) */
    if (((LAUD_COLLECT_SOUND + 4u) & ~15u) != (LAUD_COLLECT_SOUND & ~15u) ||
        ((LAUD_COLLECT_TAKE + 5u) & ~15u) != (LAUD_COLLECT_TAKE & ~15u)) {
        return 0;
    }
    if (!laud_alert_pins()) {
        return 0;
    }
    laud_fn.music = (laud_music_fn)(void *)(X4P(LAUD_MUSIC)); /* replaced by the trampoline at install */
    laud_fn.sound = (laud_sound_fn)(void *)(X4P(LAUD_SOUND));
    laud_fn.player_ship = (laud_out_fn)(void *)(X4P(LAUD_PLAYER_SHIP));
    laud_fn.space_data = (laud_data_fn)(void *)(X4P(LAUD_SPACE_DATA));
    laud_fn.filter = X4P(LAUD_SPACE_FILTER);
    laud_fn.music_state = (void **)(void *)X4P(LAUD_MUSIC_STATE);
    laud_fn.sound_manager = (void **)(void *)X4P(LAUD_SOUND_MANAGER);
    laud_fn.sound_none = X4P(LAUD_SOUND_NONE);
    laud_fn.is_class = NULL;
    laud_fn.has_music = NULL; /* virtual: read per object */
    return 1;
}

/* ---- Music: whose call it is ---- */

/* The slot a music call from `back` is about: 0 not a Player site (passes as it came). */
static unsigned laud_music_source(uintptr_t back) {
    unsigned site = 0;
    for (unsigned i = 0; i < LAUD_PLAYER_SITES && !site; i++) {
        site = back == (uintptr_t)(X4B(pnat_base, laud_player_sites[i]));
    }
    if (!site || !laud_frame_thread()) {
        return 0;
    }
    if (pstk_scope_slot) {
        return pstk_scope_slot;
    }
    if (InterlockedCompareExchange(&pres_open, 0, 0)) {
        return stats.slot;
    }
    return 1;
}
/* 1: the call reaches the music system. */
static int laud_music_keep(uintptr_t back) {
    InterlockedIncrement64(&laud_calls);
    if (!laud_on || !stats.active) {
        return 1;
    }
    const unsigned source = laud_music_source(back);
    if (!source) {
        InterlockedIncrement64(&laud_other);
        return 1;
    }
    if (source == stats.slot) {
        InterlockedIncrement64(&laud_own);
        return 1;
    }
    InterlockedIncrement64(&laud_dropped);
    return 0;
}
#include "presentation/ui/local_audio/c_kept_entry.h" /* the music entry (its return address) */

/* ---- Music: players 2..N's space music ---- */

/* X4's walk of vfunc113 from `object`: the first space parent with music, its music id; 0 none. */
static uint64_t laud_space_music(const unsigned char *object) {
    for (unsigned depth = 0; object && depth < LAUD_DEPTH; depth++) {
        uintptr_t vt = 0;
        if (!read_local(object, &vt, 8) || !vt) {
            return 0;
        }
        laud_class_fn is_class = laud_fn.is_class;
        if (!is_class && !read_local((const void *)(vt + LAUD_IS_CLASS), &is_class, 8)) {
            return 0;
        }
        if (is_class && is_class(object, LAUD_SPACE_CLASS)) {
            laud_filter_fn has = laud_fn.has_music;
            uintptr_t fvt = 0;
            if (!has && (!read_local(laud_fn.filter, &fvt, 8) || !fvt ||
                         !read_local((const void *)(fvt + 0x18), &has, 8))) {
                return 0;
            }
            if (has && has(laud_fn.filter, object)) {
                const void *macro = NULL;
                uint64_t id = 0;
                if (!read_local(object + 0x60, &macro, 8) || !macro) {
                    return 0;
                }
                const unsigned char *data = laud_fn.space_data(macro);
                return data && read_local(data + LAUD_SPACE_MUSIC, &id, 8) ? id : 0;
            }
        }
        if (!read_local(object + 0x70, &object, 8)) {
            return 0;
        }
    }
    return 0;
}
/* Every gate frame on a client of slot k >= 2: P_k's space music, when it changed, as vfunc113 starts it. */
static void laud_frame(void) {
    if (!laud_installed || !laud_on || laud_walk_off || !stats.active || stats.slot < 2 ||
        stats.slot > PILOT_SLOTS) {
        return;
    }
    const unsigned char *player = pslots[stats.slot].player;
    if (!player) {
        return;
    }
    uint64_t id = 0;
    int fault = 0;
    __try {
        id = laud_space_music(player);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        InterlockedIncrement64(&laud_walk_faults);
        laud_walk_off = 1;
        laud_why = "walk_fault";
        return;
    }
    if (!id || id == LAUD_EMPTY || id == laud_last) {
        return;
    }
    void *state = NULL;
    if (!read_local(laud_fn.music_state, &state, 8) || !state) {
        return;
    }
    laud_last = id;
    InterlockedIncrement64(&laud_spaces);
    laud_music_original()(state, LAUD_MODE_SPACE, &id);
}

/* ---- The collect sound ---- */

/* The collect sound with X4's own arguments. */
static uint64_t laud_collect_play(void) {
    uint64_t id = laud_collect_id(), minus_one;
    const double m = -1.0;
    memcpy(&minus_one, &m, 8);
    void *manager = NULL;
    if (!read_local(laud_fn.sound_manager, &manager, 8)) {
        return 0;
    }
    return laud_fn.sound(manager, &id, (void *)laud_fn.sound_none, 0, 0, 0, 0, 0, 0, 0, 0, minus_one, 9, 0,
                         0);
}
/* X4's collect sound: X4's player's controlled ship collected (slot 1's, or the open scope's slot's): its
 * client's sound only. */
static __attribute__((noinline)) uint64_t laud_collect_sound(void *manager, void *id, void *emitter,
                                                             uint64_t a4, uint64_t a5, uint64_t a6,
                                                             uint64_t a7, uint64_t a8, uint64_t a9,
                                                             uint64_t a10, uint64_t a11, uint64_t a12,
                                                             uint64_t a13, uint64_t a14, uint64_t a15) {
    const unsigned source = pstk_scope_slot ? pstk_scope_slot : 1u;
    if (laud_on && stats.active && source != stats.slot) {
        InterlockedIncrement64(&laud_collect_dropped);
        return 0;
    }
    InterlockedIncrement64(&laud_collect_p1);
    return laud_fn.sound(manager, id, emitter, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15);
}
/* X4's take; before it, on a client of slot k >= 2 whose seated ship collected (not X4's player's), the
 * sound. */
static laud_take_fn laud_take_test; /* tests: the drop's take */
static __attribute__((noinline)) void *laud_collect_take(void *drop, void *collector) {
    laud_take_fn take = laud_take_test;
    if (!take) {
        take = *(laud_take_fn *)(*(uintptr_t *)drop + LAUD_TAKE_SLOT); /* as X4's call reads it */
    }
    if (laud_on && stats.active && stats.slot >= 2 && stats.slot <= PILOT_SLOTS && !pstk_scope_slot &&
        collector) {
        const pslot_slot *s = &pslots[stats.slot];
        if (s->seated && s->player && s->ship == collector) {
            void *p1 = NULL;
            laud_fn.player_ship(NULL, &p1);
            if (p1 != collector) {
                InterlockedIncrement64(&laud_collect_own);
                laud_collect_play();
            }
        }
    }
    return take(drop, collector);
}

/* ---- Arming, check, restore ---- */

#include "presentation/ui/local_audio/alerts.h"
static void laud_restore(void);
static void laud_reset(void);
#include "presentation/ui/local_audio/c_kept.h" /* the arm: the near page and the three sites */
/* Every gate frame: every site still ours (0: lost, stop LAUD_STOP_REASON). */
static int laud_check(void) {
    if (!laud_installed) {
        return 1;
    }
    return !memcmp(X4B(pnat_base, LAUD_MUSIC), laud_music_patched, 5) &&
           !memcmp(X4B(pnat_base, LAUD_COLLECT_SOUND), laud_sound_patched, 5) &&
           !memcmp(X4B(pnat_base, LAUD_COLLECT_TAKE), laud_take_patched, 6) && laud_alert_sites_hold();
}
static void laud_restore(void) {
    if (laud_installed) {
        int clean = laud_alert_restore();
        if (!memcmp(X4B(pnat_base, LAUD_COLLECT_TAKE), laud_take_patched, 6)) {
            clean &= pview_cas(LAUD_COLLECT_TAKE, laud_take_patched, laud_take_call, 6);
        }
        if (!memcmp(X4B(pnat_base, LAUD_COLLECT_SOUND), laud_sound_patched, 5)) {
            clean &= pview_cas(LAUD_COLLECT_SOUND, laud_sound_patched, laud_sound_original, 5);
        }
        if (!memcmp(X4B(pnat_base, LAUD_MUSIC), laud_music_patched, 5)) {
            clean &= pview_cas(LAUD_MUSIC, laud_music_patched, laud_music_head, 5);
        }
        if (clean) {
            laud_installed = 0;
        } else {
            laud_why = "restore";
        }
    }
    laud_on = 0;
}
static void laud_reset(void) {
    laud_calls = laud_own = laud_dropped = laud_other = laud_spaces = laud_walk_faults = 0;
    laud_collect_p1 = laud_collect_dropped = laud_collect_own = 0;
    laud_alert_own = laud_alert_dropped = laud_alert_other = laud_alert_runs = laud_alert_x4 = 0;
    laud_alert_reset();
    laud_last = 0;
    laud_walk_off = 0;
}

/* ---- Status ---- */

static int laud_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", laud_installed);
    status_int(&row, "on", laud_on);
    status_key(&row, "music");
    status_append_i64(&row, laud_calls);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_own);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_dropped);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_other);
    status_key(&row, "spaces");
    status_append_i64(&row, laud_spaces);
    status_append_text(&row, "/");
    status_append_hex_u64(&row, laud_last);
    status_i64(&row, "walk_faults", laud_walk_faults);
    status_key(&row, "collect");
    status_append_i64(&row, laud_collect_p1);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_collect_dropped);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_collect_own);
    status_key(&row, "alert");
    status_append_int(&row, laud_alert_on);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_alert_own);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_alert_dropped);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_alert_other);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_alert_runs);
    status_append_text(&row, "/");
    status_append_i64(&row, laud_alert_x4);
    status_text(&row, "why", laud_why);
    return status_end(&row);
}
#else
#include "presentation/ui/local_audio/rust.h"
#endif
