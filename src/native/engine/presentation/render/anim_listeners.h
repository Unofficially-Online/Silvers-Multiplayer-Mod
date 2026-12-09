/* Anim listeners: an animation's waiting listeners are served by the simulation only, never by a drawing.
 * Setting an animation's state serves the listeners waiting for it, which can rebuild a station's walk mesh.
 * A client that draws or caches an object sets its states too, so it alone could serve them.
 * Here calls from the client's own parts of the frame, or under a cache build, leave the listeners waiting.
 * Turn on: native_gate_anim_listeners (on in every session; 'scopes' holds the own scopes only).
 * Limits: a listener nobody's simulation serves waits until the next simulated set.
 * History: docs/native/history/anim_listeners.md */

#ifndef X4MP_RUST_ANIM_LISTENERS /* the C module; Rust: src/native/rust/engine */
/* Entry points (the Lua surface is presentation/render/lua/anim_listeners_lua.h).
 *   animl_arm(cache_rule)            gate.anim_listeners(1|2): UI thread, before the first step
 *   animl_serve(controller, state)   called by X4: the serve function's entry, any thread that sets a state
 *   animl_restore()                  players/input/pilot_native.h pnat_restore, at the stop
 *   animl_local_context()            presentation/render/anim_clock.h, determinism/scripts/timed_sweep.h
 *   animl_status(out, capacity)      gate.anim_listeners_status(): the ANIM_LISTENERS row
 *   animl_row_text(i, out, cap)      gate.anim_listeners_row(i): one ANIM_SERVED_ROW
 *   animw_watch, animw_row_text      gate.anim_watch(...), gate.anim_watch_row(i): the rows */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_anim_listeners   true (default): scopes and cache builds | 'scopes': the scopes only
 *   native_gate_anim_watch       diagnostic: the listed objects' set-states as ANIM_SET_ROW rows
 * No stop reason: a refusal at arming names why in the row. */

#include "presentation/render/anim_listeners/types.h"

/* ---- State ---- */

/* The entry hook and its rule: UI thread at arming, the stop's restore. */
static unsigned char animl_patched[5];
static int animl_installed;
static const char *animl_why = "-";
/* Counters of the status row: the thread that sets a state, interlocked; the last hold's fields plain. */
static volatile LONG64 animl_calls, animl_waiting, animl_held[VIEW_UI_SCOPES], animl_held_cache;
/* 1: posts under a cache build are held too; 0 ('scopes'): the scopes only. */
static int animl_cache_rule = 1;
static uint64_t animl_last_tick, animl_last_state;
static unsigned animl_last_scope;
/* The served posts' count, digest and rows: the thread that sets a state writes, the UI thread reads rows. */
static volatile LONG64 animl_served;
static uint64_t animl_served_digest = 0xcbf29ce484222325ULL;
static animl_row animl_ring[ANIML_RING];
static animl_fn animl_original_test; /* tests: X4's function */
static unsigned (*animl_scope_test)(void); /* tests: the scope */
static USHORT (*animl_capture_test)(void **frames, unsigned capacity); /* tests: the stack */

/* ---- Served posts: digest and rows ---- */

/* The owner component's runtime ID; 0 when unreadable. */
static uint64_t animl_owner(unsigned char *controller) {
    unsigned char *set = NULL;
    uint64_t id = 0;
    if (controller && read_local(controller + 8, &set, 8) && set && read_local(set + 0x58, &id, 8)) {
        return id;
    }
    return 0;
}
/* FNV-1a over n bytes. */
static uint64_t animl_fnv(uint64_t h, const void *data, size_t n) {
    const unsigned char *p = data;
    while (n--) {
        h ^= *p++;
        h *= 0x100000001b3ULL;
    }
    return h;
}
/* One served post into the digest and the ring: the listeners' classes in their waiting order.
 * A class is its vtable's RVA; 0 for one outside the image. */
static void animl_note_served(unsigned char *controller, void **begin, void **end, void *state,
                              unsigned scope, void **frames, USHORT got) {
    uint64_t tick = stats.issued, s = 0, n = (uint64_t)(end - begin);
    uint64_t h = animl_served_digest;
    animl_row row;
    memset(&row, 0, sizeof(row));
    if (state) {
        read_local(state, &s, 8);
    }
    h = animl_fnv(h, &tick, 8);
    h = animl_fnv(h, &s, 8);
    h = animl_fnv(h, &scope, 4);
    h = animl_fnv(h, &n, 8);
    unsigned c = 0;
    for (void **at = begin; at < end && at < begin + 64; at++) {
        void *listener = NULL;
        uintptr_t vt = 0, rva = 0;
        if (read_local(at, &listener, 8) && listener && read_local(listener, &vt, 8) && pnat_base &&
            vt >= (uintptr_t)pnat_base && vt < (uintptr_t)X4B(pnat_base, 0x6fa9000u)) {
            rva = X4RB(pnat_base, vt);
        }
        h = animl_fnv(h, &rva, 8);
        if (c < 4) {
            row.classes[c++] = (uint32_t)rva;
        }
    }
    row.tick = tick;
    row.state = s;
    row.owner = animl_owner(controller);
    row.scope = scope;
    row.count = (uint32_t)n;
    { /* The call's X4 return addresses, outermost last; the gate's own frames skipped. */
        unsigned k = 0;
        for (USHORT i = 0; frames && i < got && k < ANIML_ROW_FRAMES; i++) {
            uintptr_t f = (uintptr_t)frames[i];
            if (pnat_base && f >= (uintptr_t)pnat_base && f < (uintptr_t)X4B(pnat_base, 0x6fa9000u)) {
                row.frames[k++] = (uint32_t)(X4RB(pnat_base, f));
            }
        }
    }
    LONG64 at = InterlockedIncrement64(&animl_served) - 1;
    animl_ring[(uint64_t)at % ANIML_RING] = row;
    animl_served_digest = h;
}
/* Served post `index` as an ANIM_SERVED_ROW; 0 when not there yet. */
static int animl_row_text(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&animl_served, 0, 0);
    status_row row = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)ANIML_RING && index < (uint64_t)(count - (LONG64)ANIML_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    animl_row r = animl_ring[index % ANIML_RING];
    unsigned klass = WORLD_KEY_NONE;
    uint64_t key = r.owner ? world_identity_key(r.owner, &klass) : 0;
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r.tick);
    status_hex64(&row, "state", r.state);
    status_hex64(&row, "key", key);
    status_uint(&row, "klass", klass);
    status_uint(&row, "scope", r.scope);
    status_uint(&row, "n", r.count);
    status_key(&row, "classes");
    status_append_hex(&row, r.classes[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.classes[1]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.classes[2]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.classes[3]);
    status_key(&row, "frames");
    status_append_hex(&row, r.frames[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[1]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[2]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[3]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[4]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[5]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[6]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[7]);
    for (unsigned i = 8; i < ANIML_ROW_FRAMES && status_fits(&row); i++) {
        status_append_text(&row, ",");
        status_append_hex(&row, r.frames[i]);
    }
    return status_end(&row);
}

/* ---- Cache builds on the stack ---- */

/* Whether a captured stack holds a frame of the cache build. */
static int animl_under_cache(void **frames, USHORT got) {
    for (USHORT i = 0; i < got; i++) {
        uintptr_t f = (uintptr_t)frames[i];
        if (pnat_base && f > (uintptr_t)X4B(pnat_base, ANIML_CACHE_LO) &&
            f <= (uintptr_t)X4B(pnat_base, ANIML_CACHE_HI)) {
            return 1;
        }
    }
    return 0;
}

/* ---- Anim watch (diagnostic) ---- */

/* Every set-state of an animation whose owner is a watched object, or lies under one, is an ANIM_SET_ROW.
 * A row holds the tick, the owner's portable key, the state, the scope and eight X4 return addresses.
 * The scope is view_ui_scope's, 7 under a cache build, 0 the simulation's own. Nothing is changed by it. */
static unsigned char *join_object(uint64_t runtime); /* session/join/join_world.h */
/* The watched objects: UI thread (Lua). The rows: the setting thread writes, the UI thread reads. */
static uint64_t animw_watch[ANIMW_MAX];
static unsigned animw_count;
static animw_row animw_ring[ANIMW_RING];
static volatile LONG64 animw_rows;
/* One set-state: a row when its owner or one of its parents is watched. */
static void animw_note(unsigned char *controller, void *state) {
    const uint64_t owner = animl_owner(controller);
    if (!owner) {
        return;
    }
    unsigned char *at = join_object(owner);
    int hit = 0;
    for (unsigned depth = 0; at && depth < 7 && !hit; depth++) {
        uint64_t id = 0;
        if (!read_local(at + 8, &id, 8)) {
            break;
        }
        for (unsigned i = 0; i < animw_count; i++) {
            if (animw_watch[i] == id) {
                hit = 1;
            }
        }
        if (!read_local(at + 0x70, &at, 8)) {
            break;
        }
    }
    if (!hit) {
        return;
    }
    animw_row r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.owner = owner;
    if (state) {
        read_local(state, &r.state, 8);
    }
    void *frames[ANIML_FRAMES];
    USHORT got = animl_capture_test ? animl_capture_test(frames, ANIML_FRAMES)
                                    : RtlCaptureStackBackTrace(0, ANIML_FRAMES, frames, NULL);
    const unsigned scope = animl_scope_test ? animl_scope_test() : view_ui_scope();
    r.scope = scope != VIEW_UI_NONE ? scope : animl_under_cache(frames, got) ? 7u : 0u;
    for (USHORT i = 0, k = 0; i < got && k < 8; i++) {
        uintptr_t f = (uintptr_t)frames[i];
        if (pnat_base && f >= (uintptr_t)pnat_base && f < (uintptr_t)X4B(pnat_base, 0x6fa9000u)) {
            r.frames[k++] = (uint32_t)(X4RB(pnat_base, f));
        }
    }
    LONG64 n = InterlockedIncrement64(&animw_rows) - 1;
    animw_ring[(uint64_t)n % ANIMW_RING] = r;
}
/* Row `index` as an ANIM_SET_ROW; 0 when not there yet. */
static int animw_row_text(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&animw_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)ANIMW_RING && index < (uint64_t)(count - (LONG64)ANIMW_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    animw_row r = animw_ring[index % ANIMW_RING];
    unsigned klass = WORLD_KEY_NONE;
    const uint64_t key = world_identity_key(r.owner, &klass);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r.tick);
    status_hex64(&row, "key", key);
    status_hex64(&row, "state", r.state);
    status_uint(&row, "scope", r.scope);
    status_key(&row, "frames");
    status_append_hex(&row, r.frames[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[1]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[2]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[3]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[4]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[5]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[6]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[7]);
    return status_end(&row);
}

/* ---- Who is asking: local context ---- */

/* core/scope_flags.h (included later in core/gate.c) */
static unsigned scf_quick(unsigned query);
static void scf_compare(unsigned query, unsigned walk, unsigned flags);

/* Whether a sequence with waiting listeners is sampled by what a client draws: the render pass, a camera
 * event, or a cache build on the stack. 0 otherwise: the simulation's, or the rule is not armed.
 * A player's own code is not held: a presentation scope, the UI's Move, a view call and the dispatch of a
 * presentation ID carry a player's actions. */
static unsigned animl_local_context(void) {
    if (!animl_installed) {
        return 0;
    }
    const unsigned scope = animl_scope_test ? animl_scope_test() : view_ui_scope();
    if (scope == VIEW_UI_RENDER || scope == VIEW_UI_CAMERA) {
        return scope;
    }
    if (scope != VIEW_UI_NONE || !animl_cache_rule) {
        return 0;
    }
    /* the scope flags' quick answer first (SCF_Q_CACHE, core/scope_flags.h); 1: no cache build here */
    const unsigned quick = animl_capture_test ? 0u : scf_quick(1u);
    if (quick == 1u) {
        return 0;
    }
    if (quick == 3u) {
        return VIEW_UI_SCOPES; /* a cache build is active here ('active') */
    }
    void *frames[ANIML_FRAMES];
    const USHORT got = animl_capture_test ? animl_capture_test(frames, ANIML_FRAMES)
                                          : unwind_capture(0, ANIML_FRAMES, frames, NULL);
    const int under = animl_under_cache(frames, got);
    if (quick == 2u || quick == 4u) {
        scf_compare(1u, (unsigned)(under != 0), quick == 4u);
    }
    return under ? VIEW_UI_SCOPES : 0;
}

/* ---- The hook: serve or hold ---- */

/* 1: served by X4's function; 0: held (the listeners keep waiting). */
static int animl_serve_impl(animl_fn original, unsigned char *controller, void *state) {
    void *begin = NULL, *end = NULL;
    InterlockedIncrement64(&animl_calls);
    if (animw_count) {
        animw_note(controller, state);
    }
    if (controller && read_local(controller + ANIML_WAIT_BEGIN, &begin, 8) &&
        read_local(controller + ANIML_WAIT_END, &end, 8) && begin != end) {
        InterlockedIncrement64(&animl_waiting);
        const unsigned scope = animl_scope_test ? animl_scope_test() : view_ui_scope();
        if (scope != VIEW_UI_NONE && scope < VIEW_UI_SCOPES) {
            InterlockedIncrement64(&animl_held[scope]);
            animl_last_tick = stats.issued;
            animl_last_scope = scope;
            animl_last_state = 0;
            if (state) {
                read_local(state, &animl_last_state, 8);
            }
            return 0;
        }
        void *frames[ANIML_FRAMES];
        USHORT got = animl_capture_test ? animl_capture_test(frames, ANIML_FRAMES)
                                        : unwind_capture(0, ANIML_FRAMES, frames, NULL);
        if (animl_cache_rule && !animl_capture_test &&
            InterlockedCompareExchange(&unwind_compare_on, 0, 0)) { /* native_gate_unwind_compare */
            void *old[ANIML_FRAMES];
            const USHORT m = RtlCaptureStackBackTrace(0, ANIML_FRAMES, old, NULL);
            unwind_compare_note(UNWIND_TEST_ANIML, got > m, (uint32_t)animl_under_cache(old, m),
                                (uint32_t)animl_under_cache(frames, got), stats.issued);
        }
        if (animl_cache_rule && animl_under_cache(frames, got)) {
            InterlockedIncrement64(&animl_held_cache);
            animl_last_tick = stats.issued;
            animl_last_scope = VIEW_UI_SCOPES;
            animl_last_state = 0;
            if (state) {
                read_local(state, &animl_last_state, 8);
            }
            return 0;
        }
        animl_note_served(controller, (void **)begin, (void **)end, state, scope, frames, got);
    }
    original(controller, state);
    return 1;
}
/* X4's serve function, at its entry through the stub on the slots' near page. */
static __attribute__((noinline)) void animl_serve(void *controller, void *state) {
    animl_serve_impl(animl_original_test ? animl_original_test
                                         : (animl_fn)(void *)(pslot_page + ANIML_TRAMPOLINE),
                     controller, state);
}

/* ---- Arm and restore ---- */

#include "presentation/render/anim_listeners/c_kept.h"
/* At the stop: X4's entry back. */
static void animl_restore(void) {
    if (animl_installed && pview_cas(ANIML_TARGET, animl_patched, animl_head, 5)) {
        animl_installed = 0;
    }
}

/* ---- Status ---- */

/* The ANIM_LISTENERS row. */
static int animl_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", animl_installed);
    status_text(&row, "why", animl_why);
    status_i64(&row, "calls", animl_calls);
    status_i64(&row, "waiting", animl_waiting);
    status_key(&row, "held");
    status_append_i64(&row, animl_held[VIEW_UI_PRESENT]);
    status_append_text(&row, "/");
    status_append_i64(&row, animl_held[VIEW_UI_VIEW]);
    status_append_text(&row, "/");
    status_append_i64(&row, animl_held[VIEW_UI_DISPATCH]);
    status_append_text(&row, "/");
    status_append_i64(&row, animl_held[VIEW_UI_RENDER]);
    status_append_text(&row, "/");
    status_append_i64(&row, animl_held[VIEW_UI_SLOT6]);
    status_append_text(&row, "/");
    status_append_i64(&row, animl_held[VIEW_UI_CAMERA]);
    status_append_text(&row, "/");
    status_append_i64(&row, animl_held_cache);
    status_key(&row, "last");
    status_append_u64(&row, animl_last_tick);
    status_append_text(&row, ":");
    status_append_uint(&row, animl_last_scope);
    status_append_text(&row, ":");
    status_append_hex64(&row, animl_last_state);
    status_i64(&row, "served", animl_served);
    status_hex64(&row, "digest", animl_served_digest);
    return status_length(&row);
}
#else
#include "presentation/render/anim_listeners/rust.h"
#endif
