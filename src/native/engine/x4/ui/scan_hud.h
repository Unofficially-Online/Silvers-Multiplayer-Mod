/* Scan event dispatch and presentation state shared by the two gates. Keep the simulation's
 * listeners intact. Only redirect the three HUD listener classes. The local slot borrows the
 * presentation target and progress after the long range charge. Restore them before it leaves. */
enum {
    SCM_HUD_STARTED,
    SCM_HUD_FINISHED,
    SCM_HUD_ABORTED,
    SCM_HUD_KINDS
};
#define SCM_HUD_DISPATCH_SLOT 0x10u
#define SCM_HUD_DISPATCH_SIZE 0xbfu
#define SCM_HUD_LISTENERS_MAX 256
static const struct {
    unsigned event, dispatch, ui, handler, type;
    const char *sha;
} scm_hud_kind[SCM_HUD_KINDS] = {
        /* U::ScanStartedEvent, its dispatch, XAnark::AnarkScanStartedEventInterface, the typed
         * handler's slot (195), its type */
        {0x2ba84a8u, 0x9c39e0u, 0x2bc57c8u, 0x618u, 0x19bu,
         "d89ba899892a1ac26bb5b001e610faa3337e1d74c8660ae9a25374ace8fd2d24"},
        /* U::ScanFinishedEvent, ..., AnarkScanFinishedEventInterface (194) */
        {0x2ba84e0u, 0x9c3920u, 0x2bc7b48u, 0x610u, 0x19au,
         "823aceea4ceb1c7b532f5e6e9e82f1c53c87bf63375d37afb509a58eb466a457"},
        /* U::ScanAbortedEvent, ..., AnarkScanAbortedEventInterface (193) */
        {0x2ba85f8u, 0x9c3860u, 0x2bc8d08u, 0x608u, 0x199u,
         "3b1ba2be0034dd869555a873a0f75c837ace15b29b4e1c8bf3f45aca8d509f6c"}};
typedef void (*scm_hud_dispatch_fn)(void *event, void *listener, void *source, double time);
typedef void (*scm_hud_handler_fn)(void *listener, void *source, double time, void *ship, void *target);
typedef unsigned char *(*scm_hud_lookup_fn)(void *source, unsigned type, unsigned char create);
typedef struct {
    int wanted, on, installed;
    const char *why;
    scm_hud_dispatch_fn original[SCM_HUD_KINDS];
    scm_hud_lookup_fn lookup;
    volatile LONG64 kept, delivered[SCM_HUD_KINDS], presented, faults;
    unsigned char *target;
    unsigned char saved_target[8], saved_progress[4];
    int open;
    const unsigned char *finished_player;
} scm_hud_data;
static scm_hud_data *scm_hud_state(void) {
    static scm_hud_data state = {.why = "-"};
    return &state;
}
#define scm_hud (*scm_hud_state())
static void scm_hud_reset(void) {
    scm_hud.on = 0;
    scm_hud.target = NULL;
    scm_hud.finished_player = NULL;
    scm_hud.kept = scm_hud.presented = scm_hud.faults = 0;
    memset((void *)scm_hud.delivered, 0, sizeof(scm_hud.delivered));
}
#ifndef X4MP_RUST_SCAN_MODE
static unsigned char *scm_hud_read_target(const unsigned char *player) {
    unsigned char *target = NULL;
    if (player) {
        read_local(player + SCM_TARGET, &target, 8);
    }
    return target;
}
#endif
static int scm_hud_is_ui(unsigned kind, void *listener) {
    void *vtable = NULL;
    return listener && pnat_base && read_local(listener, &vtable, 8) &&
           vtable == (void *)(X4B(pnat_base, scm_hud_kind[kind].ui));
}
/* The source as X4 hands it on: X4's own player, by object or by ID. */
static int scm_hud_from_first(void *source) {
    uint64_t id = 0;
    return pslot_p1 && source &&
           (source == (void *)pslot_p1 ||
            (read_local(pslot_p1 + 8, &id, 8) && id && source == (void *)(uintptr_t)id));
}
static void scm_hud_dispatch(unsigned kind, void *event, void *listener, void *source, double time) {
    if (scm_hud.on && pstk_capture_slot >= 2 && scm_hud_is_ui(kind, listener) && scm_hud_from_first(source)) {
        InterlockedIncrement64(&scm_hud.kept);
        return;
    }
    scm_hud.original[kind](event, listener, source, time);
}
static void scm_hud_started(void *event, void *listener, void *source, double time) {
    scm_hud_dispatch(SCM_HUD_STARTED, event, listener, source, time);
}
static void scm_hud_finished(void *event, void *listener, void *source, double time) {
    scm_hud_dispatch(SCM_HUD_FINISHED, event, listener, source, time);
}
static void scm_hud_aborted(void *event, void *listener, void *source, double time) {
    scm_hud_dispatch(SCM_HUD_ABORTED, event, listener, source, time);
}
static const scm_hud_dispatch_fn scm_hud_mine[SCM_HUD_KINDS] = {scm_hud_started, scm_hud_finished,
                                                                scm_hud_aborted};
/* The HUD listeners of one class on X4's own player get their typed handler called, as X4's
 * delivery calls it. */
static void scm_hud_deliver(unsigned kind, void *ship, void *target, double now) {
    unsigned char *const first = pslot_p1, *entry = NULL;
    void **at = NULL, **end = NULL;
    if (!scm_hud.on || !first || !scm_hud.lookup || kind >= SCM_HUD_KINDS) {
        return;
    }
    __try {
        entry = scm_hud.lookup(first, scm_hud_kind[kind].type, 0);
        if (entry && read_local(entry + 8, &at, 8) && read_local(entry + 0x10, &end, 8) && at && end > at &&
            end - at <= SCM_HUD_LISTENERS_MAX) {
            for (; at < end; at++) {
                void *const listener = *at;
                if (!scm_hud_is_ui(kind, listener)) {
                    continue;
                }
                (*(scm_hud_handler_fn **)listener)[scm_hud_kind[kind].handler / 8u](listener, first, now,
                                                                                    ship, target);
                InterlockedIncrement64(&scm_hud.delivered[kind]);
            }
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        InterlockedIncrement64(&scm_hud.faults);
    }
}
#include "x4/ui/scan_levels.h"

static void scm_present_enter(unsigned char *p1, unsigned k) {
    unsigned char *target = NULL;
    if (!scm_hud.on || scm_hud.open || !p1 || k < 2 || k > PILOT_SLOTS || !pslots[k].player ||
        pslots[k].player == p1) {
        return;
    }
    const unsigned char *own = pslots[k].player;
    if (!read_local(own + SCM_TARGET, &target, 8)) {
        return;
    }
    memcpy(scm_hud.saved_target, p1 + SCM_TARGET, 8);
    memcpy(scm_hud.saved_progress, p1 + SCM_PROGRESS, 4);
    scm_hud.open = 1;
    memcpy(p1 + SCM_TARGET, &target, 8);
    if (target) {
        memcpy(p1 + SCM_PROGRESS, own + SCM_PROGRESS, 4);
        InterlockedIncrement64(&scm_hud.presented);
    }
    if (scm_levels.installed) {
        scm_levels.own = (unsigned char *)own;
    }
}
static void scm_present_leave(unsigned char *p1) {
    if (!scm_hud.open) {
        return;
    }
    scm_hud.open = 0;
    scm_levels.own = NULL;
    memcpy(p1 + SCM_TARGET, scm_hud.saved_target, 8);
    memcpy(p1 + SCM_PROGRESS, scm_hud.saved_progress, 4);
}
static int scm_hud_uninstall(void) {
    int ok = 1;
    for (unsigned i = 0; i < SCM_HUD_KINDS && scm_hud.installed; i++) {
        if (!pnat_swap8(X4B(pnat_base, scm_hud_kind[i].event) + SCM_HUD_DISPATCH_SLOT,
                        (void *)scm_hud_mine[i], (void *)scm_hud.original[i], 1)) {
            ok = 0;
        }
    }
    if (ok) {
        scm_hud.installed = 0;
    }
    scm_hud.on = 0;
    scm_hud.target = NULL;
    return ok;
}
/* The three dispatch slots, pinned (the functions and X4's lookup); else nothing is installed
 * and the HUD stays X4's. */
static int scm_hud_install(void) {
    if (scm_hud.installed) {
        return 1;
    }
    if (!pnat_base ||
        !hash_ok(X4B(pnat_base, PVEHK_FWD_LOOKUP), PVEHK_FWD_LOOKUP_SIZE, PVEHK_FWD_LOOKUP_SHA)) {
        scm_hud.why = "pins";
        return 0;
    }
    for (unsigned i = 0; i < SCM_HUD_KINDS; i++) {
        if (!hash_ok(X4B(pnat_base, scm_hud_kind[i].dispatch), SCM_HUD_DISPATCH_SIZE, scm_hud_kind[i].sha)) {
            scm_hud.why = "pins";
            return 0;
        }
    }
    for (unsigned i = 0; i < SCM_HUD_KINDS; i++) {
        scm_hud.original[i] = (scm_hud_dispatch_fn)(void *)(X4B(pnat_base, scm_hud_kind[i].dispatch));
        if (!pnat_swap8(X4B(pnat_base, scm_hud_kind[i].event) + SCM_HUD_DISPATCH_SLOT,
                        (void *)scm_hud.original[i], (void *)scm_hud_mine[i], 1)) {
            while (i--) {
                (void)pnat_swap8(X4B(pnat_base, scm_hud_kind[i].event) + SCM_HUD_DISPATCH_SLOT,
                                 (void *)scm_hud_mine[i], (void *)scm_hud.original[i], 1);
            }
            scm_hud.why = "slot";
            return 0;
        }
    }
    scm_hud.lookup = (scm_hud_lookup_fn)(void *)(X4B(pnat_base, PVEHK_FWD_LOOKUP));
    scm_hud.installed = 1;
    scm_hud.why = "-";
    return 1;
}
