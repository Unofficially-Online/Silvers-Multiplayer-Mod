/* Head own: the camera's cockpit head sways only with this client's own player's ship.
 * X4 gives the camera one head, made for the pilot who sat down last, and every player's seat changes run on
 * every client, so another player's turns, boost and travel drive moved this player's view and map.
 * Here X4 makes a head only for this client's own player and drops only the head of the controller that ends;
 * each gate tick a head made for another player is swept off. Display only.
 * Turn on: native_gate_head_own (on in every session; 'observe' only counts). Stop 263 when a hook is lost.
 * History: docs/native/history/head_own.md */

#ifndef X4MP_RUST_HEAD_OWN /* the C module; Rust: src/native/rust/engine */
/* Entry points (the Lua surface is presentation/render/lua/head_own_lua.h).
 *   hown_arm(mode)                gate.head_own(1|2): before the first tick, frame thread
 *   hown_intact()                 core/gate.c, every gate tick: both hooks ours, else stop HOWN_STOP_REASON
 *   hown_sweep()                  core/gate.c, every gate tick on the frame thread: other slots' heads off
 *   hown_restore()                core/gate.c, at the stop
 *   hown_status(out, capacity)    gate.head_own_status(): the HEAD_OWN row
 *   hown_pin_view(...)            players/camera/fpc_base.h fpcb_pin_hash: other pins see X4's bytes
 *   hown_slot_of(controller)      diagnostics/watches/map_watch.h mwatch_row: a head's slot, with HOWN_OWNER
 *   hown_make(controller)         called by X4: the head maker's entry, through the stub on the near page
 *   hown_drop()                   called by X4: the head drop's entry, through the stub on the near page */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_head_own   true (default) | 'observe': counts what it would skip or keep, X4 does as it does.
 * Stop reason HOWN_STOP_REASON: a hook was lost. */

#include "presentation/render/head_own/types.h"

/* ---- State ---- */

/* The patches and the mode: written at arming and the stop (frame thread), read by the hooks. */
static unsigned char hown_make_patched[5], hown_drop_patched[5];
static unsigned char *hown_page;
static int hown_installed, hown_mode;
static const char *hown_why = "-";
/* Counters of the status row: any thread X4 runs the hooks on, interlocked. */
static volatile LONG64 hown_asked, hown_made, hown_skipped, hown_dropped, hown_kept, hown_plain, hown_foreign,
        hown_swept;
/* X4's functions and globals, set at arming; tests set their own. */
static hown_make_fn hown_make_original; /* the trampoline (tests: theirs) */
static hown_unlink_fn hown_unlink; /* X4's 0x9828a0 (tests: theirs) */
#include "presentation/render/head_own/c_shared.h"
static uintptr_t hown_head_vtable; /* the CockpitHead class's vtable (status rows; tests: theirs) */
static unsigned hown_own_test; /* tests: this client's own slot */

/* ---- Whose head ---- */

/* This client's own slot. */
static unsigned hown_own(void) {
    return hown_own_test ? hown_own_test : pstk_capture_slot ? pstk_capture_slot : 1u;
}
/* The slot whose PlayerController this is: 1 X4's own player's (the controller of slot 1's ship), k a slot's,
 * 0 none. */
static unsigned hown_slot_of(const void *controller) {
    unsigned char *ship = pilot_slot_count >= 1 ? pilot_slots[0].object : NULL, *c1 = NULL;
    if (!controller) {
        return 0;
    }
    if (ship && read_local(ship + HOWN_SHIP_CONTROLLER, &c1, 8) && c1 == controller) {
        return 1;
    }
    return pslot_of(controller);
}
/* Whose head X4 makes now: the frame thread's open slot scope, else the controller's slot, else X4's own
 * player's (1). */
static unsigned hown_maker(const void *controller) {
    const unsigned scope = GetCurrentThreadId() == ui_thread ? pstk_scope_slot : 0u,
                   of = pslot_of(controller);
    return scope ? scope : of ? of : 1u;
}

/* ---- The hooks ---- */

/* X4's head maker, at its entry: no head when it would be made for another client's player. */
static __attribute__((noinline)) void hown_make(void *controller) {
    InterlockedIncrement64(&hown_asked);
    if (hown_mode != HOWN_OFF && hown_maker(controller) != hown_own()) {
        InterlockedIncrement64(&hown_skipped);
        if (hown_mode == HOWN_ON) {
            return;
        }
    }
    InterlockedIncrement64(&hown_made);
    hown_make_original(controller);
}
/* The camera's head links, walked with X4's own calls: the one made for `controller` (NULL: none), and the
 * first one. */
static void hown_heads(unsigned char *camera, const void *controller, unsigned char **mine,
                       unsigned char **first) {
    unsigned char *link = NULL;
    *mine = *first = NULL;
    if (!read_local(camera + HOWN_CHAIN, &link, 8)) {
        return;
    }
    for (unsigned n = 0; link && n < HOWN_LINKS; n++) {
        void *const *vt = *(void *const *const *)(void *)link;
        if (((hown_isa_fn)vt[HOWN_ISA_SLOT])(link, HOWN_HEAD_CLASS)) {
            unsigned char *owner = NULL;
            if (!*first) {
                *first = link;
            }
            if (controller && read_local(link + HOWN_OWNER, &owner, 8) && owner == controller) {
                *mine = link;
                return;
            }
        }
        link = ((hown_next_fn)vt[HOWN_NEXT_SLOT])(link);
    }
}
/* X4's head drop, at its entry: at a controller's end only its own head goes, else X4's own rule. */
static __attribute__((noinline)) void hown_drop(void) {
    unsigned char *universe = hown_universe ? *hown_universe : NULL, *camera = NULL, *mine = NULL,
                  *first = NULL;
    if (!universe || !read_local(universe + HOWN_CAMERA, &camera, 8) || !camera) {
        return;
    }
    void *const ending = pslot_ending_thread == GetCurrentThreadId() ? pslot_ending : NULL;
    hown_heads(camera, ending, &mine, &first);
    if (hown_mode == HOWN_ON && ending) {
        if (mine) {
            hown_unlink(camera, mine);
            InterlockedIncrement64(&hown_dropped);
        } else if (first) {
            InterlockedIncrement64(&hown_kept);
        }
        return;
    }
    if (ending && first && first != mine) {
        InterlockedIncrement64(&hown_kept); /* observe: what it would have kept */
    }
    if (first) {
        hown_unlink(camera, first);
    }
    InterlockedIncrement64(&hown_plain);
}

/* ---- The sweep ---- */

/* Every gate tick: a head made for another slot's controller goes off this client's camera.
 * Only on the frame thread outside every scope: in a presentation scope the seat cameras hold the chain. */
static void hown_sweep(void) {
    unsigned char *universe = hown_universe ? *hown_universe : NULL, *camera = NULL, *link = NULL;
    const unsigned own = hown_own();
    if (hown_mode != HOWN_ON || pstk_scope_slot || GetCurrentThreadId() != ui_thread ||
        InterlockedCompareExchange(&pres_open, 0, 0) || pwcam_open || !universe || !hown_head_vtable ||
        !read_local(universe + HOWN_CAMERA, &camera, 8) || !camera ||
        !read_local(camera + HOWN_CHAIN, &link, 8)) {
        return;
    }
    for (unsigned i = 0; link && i < HOWN_LINKS; i++) {
        uintptr_t vt = 0;
        unsigned char *owner = NULL, *next = NULL;
        if (!read_local(link, &vt, 8) || !read_local(link + PWCAM_NEXT, &next, 8)) {
            return;
        }
        if (vt == hown_head_vtable && read_local(link + HOWN_OWNER, &owner, 8)) {
            const unsigned k = hown_slot_of(owner);
            if (k && k != own) {
                hown_unlink(camera, link);
                InterlockedIncrement64(&hown_swept);
            }
        }
        link = next;
    }
}

/* ---- Install, check, restore ---- */

/* Another module's pin of the two hooked functions sees X4's own bytes; pilot_walk_camera pins one of
 * them, and asks again at a UI reload. 1: answered into *ok. */
static int hown_pin_view(const unsigned char *base, unsigned rva, unsigned size, const char *sha, int *ok) {
    const unsigned char *head = rva == HOWN_MAKE ? hown_make_head : rva == HOWN_DROP ? hown_drop_head : NULL;
    if (!head || !hown_installed || base != pnat_base || size < 5 || size > HOWN_DROP_SIZE + 0x100u) {
        return 0;
    }
    unsigned char copy[HOWN_DROP_SIZE + 0x100u];
    memcpy(copy, X4B(base, rva), size);
    memcpy(copy, head, 5);
    *ok = hash_ok(copy, size, sha);
    return 1;
}
/* The entry's jump to our stub, written by compare-and-swap. */
static int hown_entry(unsigned rva, unsigned stub, const unsigned char head[5], unsigned char patched[5]) {
    const int32_t rel = (int32_t)((intptr_t)(hown_page + stub) - (intptr_t)(X4B(pnat_base, rva) + 5));
    patched[0] = 0xe9;
    memcpy(patched + 1, &rel, 4);
    return pview_cas(rva, head, patched, 5);
}
/* gate.head_own(1) on, (2) observe: before the first tick, on the frame thread. */
static int hown_arm(int mode) {
    DWORD old, ignored;
    if (hown_installed) {
        if (mode == HOWN_ON || mode == HOWN_OBSERVE) {
            hown_mode = mode;
        }
        return hown_mode == mode;
    }
    if (mode != HOWN_ON && mode != HOWN_OBSERVE) {
        hown_why = "mode";
        return 0;
    }
    if (stats.issued || !pnat_base) {
        hown_why = stats.issued ? "late" : "no_image";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, HOWN_MAKE), HOWN_MAKE_PIN, HOWN_MAKE_SHA) ||
        memcmp(X4B(pnat_base, HOWN_MAKE), hown_make_head, 5) ||
        !hash_ok(X4B(pnat_base, HOWN_DROP), HOWN_DROP_SIZE, HOWN_DROP_SHA) ||
        memcmp(X4B(pnat_base, HOWN_DROP), hown_drop_head, 5) ||
        !hash_ok(X4B(pnat_base, HOWN_UNLINK), HOWN_UNLINK_SIZE, HOWN_UNLINK_SHA)) {
        hown_why = "pins";
        return 0;
    }
    if (!hown_page && !(hown_page = pslot_alloc_page())) {
        hown_why = "page";
        return 0;
    }
    if (!VirtualProtect(hown_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        hown_why = "protect";
        return 0;
    }
    pview_abs_jump(hown_page + HOWN_MAKE_STUB, (void *)hown_make);
    memcpy(hown_page + HOWN_MAKE_TRAMPOLINE, hown_make_head, 5);
    pview_abs_jump(hown_page + HOWN_MAKE_TRAMPOLINE + 5, X4B(pnat_base, HOWN_MAKE) + 5);
    pview_abs_jump(hown_page + HOWN_DROP_STUB, (void *)hown_drop);
    if (!VirtualProtect(hown_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        hown_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), hown_page, PVIEW_PAGE);
    hown_make_original = (hown_make_fn)(void *)(hown_page + HOWN_MAKE_TRAMPOLINE);
    hown_unlink = (hown_unlink_fn)(void *)(X4B(pnat_base, HOWN_UNLINK));
    hown_universe = (unsigned char *const volatile *)(void *)(X4B(pnat_base, VPL_UNIVERSE));
    hown_head_vtable = (uintptr_t)(X4B(pnat_base, PWCAM_HEAD_VTABLE));
    hown_mode = mode;
    if (!hown_entry(HOWN_MAKE, HOWN_MAKE_STUB, hown_make_head, hown_make_patched)) {
        hown_mode = HOWN_OFF;
        hown_why = "make_entry";
        return 0;
    }
    if (!hown_entry(HOWN_DROP, HOWN_DROP_STUB, hown_drop_head, hown_drop_patched)) {
        pview_cas(HOWN_MAKE, hown_make_patched, hown_make_head, 5);
        hown_mode = HOWN_OFF;
        hown_why = "drop_entry";
        return 0;
    }
    hown_installed = 1;
    hown_why = "-";
    return 1;
}
/* Every gate tick: both entries still jump to us (0: lost, stop 263). */
static int hown_intact(void) {
    return !hown_installed || (!memcmp(X4B(pnat_base, HOWN_MAKE), hown_make_patched, 5) &&
                               !memcmp(X4B(pnat_base, HOWN_DROP), hown_drop_patched, 5));
}
/* At the stop: X4's two entries back. */
static void hown_restore(void) {
    if (hown_installed && pview_cas(HOWN_DROP, hown_drop_patched, hown_drop_head, 5) &&
        pview_cas(HOWN_MAKE, hown_make_patched, hown_make_head, 5)) {
        hown_installed = 0;
    }
    hown_mode = HOWN_OFF;
}

/* ---- Status ---- */

/* The camera's head links now, read only on the frame thread: their slots into out.
 * Like "1+2"; "0" none, "?" not a player's. 1 when one of them is another slot's, counted as foreign. */
static int hown_heads_now(char *out, size_t capacity) {
    unsigned char *universe = hown_universe ? *hown_universe : NULL, *camera = NULL, *link = NULL;
    size_t n = 0;
    int foreign = 0;
    const unsigned own = hown_own();
    if (capacity) {
        out[0] = 0;
    }
    if (!universe || !hown_head_vtable || !read_local(universe + HOWN_CAMERA, &camera, 8) || !camera ||
        !read_local(camera + HOWN_CHAIN, &link, 8)) {
        snprintf(out, capacity, "-");
        return 0;
    }
    for (unsigned i = 0; link && i < HOWN_LINKS; i++) {
        uintptr_t vt = 0;
        unsigned char *owner = NULL;
        if (!read_local(link, &vt, 8)) {
            break;
        }
        if (vt == hown_head_vtable) {
            const unsigned k = read_local(link + HOWN_OWNER, &owner, 8) ? hown_slot_of(owner) : 0;
            if (k && k != own) {
                foreign = 1;
            }
            if (n + 4 < capacity) {
                n += (size_t)snprintf(out + n, capacity - n, "%s%c", n ? "+" : "",
                                      k ? (char)('0' + (k % 10)) : '?');
            }
        }
        if (!read_local(link + PWCAM_NEXT, &link, 8)) {
            break;
        }
    }
    if (!n) {
        snprintf(out, capacity, "0");
    }
    return foreign;
}
/* The HEAD_OWN row. */
static int hown_status(char *out, size_t capacity) {
    char heads[40];
    if (hown_heads_now(heads, sizeof(heads))) {
        InterlockedIncrement64(&hown_foreign);
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", hown_installed);
    status_int(&row, "on", hown_mode != HOWN_OFF);
    status_text(&row, "mode", hown_mode == HOWN_ON ? "on" : hown_mode == HOWN_OBSERVE ? "observe" : "off");
    status_i64(&row, "asked", hown_asked);
    status_i64(&row, "made", hown_made);
    status_i64(&row, "skipped", hown_skipped);
    status_i64(&row, "dropped", hown_dropped);
    status_i64(&row, "kept", hown_kept);
    status_i64(&row, "plain", hown_plain);
    status_i64(&row, "swept", hown_swept);
    status_text(&row, "head", heads);
    status_i64(&row, "foreign", hown_foreign);
    status_uint(&row, "own", hown_own());
    status_text(&row, "why", hown_why);
    return status_end(&row);
}
#else
#include "presentation/render/head_own/rust.h"
#endif
