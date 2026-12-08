/* Pilot slots, part: the seated slots' updates, run where X4 runs its own player's in the frame. */

/* ---- The slots' updates ---- */

/* The seat's ship died earlier in this frame (pilot_death): gone from the registry or its hull at zero, the
 * same frame on every client. What would run in the seat's frame skips it; the next pass ends the seat or the
 * walk. */
static int pslot_ship_dying(const pslot_slot *s) {
    double hull = 1.0;
    if (!pdeath_armed || !s->ship) {
        return 0;
    }
    return !pdeath_find || pdeath_find(pdeath_map, s->runtime, 4) != s->ship ||
           (read_local(s->ship + PDEATH_HULL, &hull, 8) && fabs(hull) < PDEATH_HULL_EPSILON);
}
static int pslot_controller_has(unsigned char *ship, int cls, const void *which);
static volatile LONG64 pslot_update_orphans; /* updates left out because the seat's controller was gone */
static void pslot_update_slots(double now) {
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        pslot_slot *s = &pslots[k];
        if (!s->seated || s->walking || s->docked || !s->controller) {
            continue; /* on foot: no PlayerController, its FPC updates at 9fe604; docked: none either */
        }
        if (pslot_ship_dying(s)) {
            continue; /* its ship died earlier in this frame: the next pass ends the seat */
        }
        /* X4 ended the seat earlier in this frame (its controller deleted): the next pass sees to it. */
        if (pslot_controller_has(s->ship, 0, s->controller) != 1) {
            InterlockedIncrement64(&pslot_update_orphans);
            continue;
        }
        if (!pslot_enter(k)) {
            pslot_async("update_scope");
            return;
        }
        InterlockedIncrement64(&s->updates);
        int left = 0;
        __try {
            pslot_fn.update(s->controller, now);
        } __finally {
            left = pslot_leave(k);
        }
        if (!left) {
            pslot_async("update_leave");
            return;
        }
    }
}
/* Diagnostics: the update's clock by its two ways (bits) and the pass's tick (status upd=). */
static uint64_t pslot_hook_now, pslot_pass_now, pslot_pass_tick;
/* The call at 9fe2d7: the canonical update, then every seated slot in its scope. */
static void pslot_update(void *controller, double now) {
    pslot_fn.update(controller, now);
    memcpy(&pslot_hook_now, &now, 8);
    InterlockedIncrement64(&pslot_hook_calls);
    if (!pslot_frame_thread() || pstk_scope_slot) {
        pslot_async("update_outside_frame");
        return;
    }
    pslot_update_tick = stats.issued;
    InterlockedIncrement64(&pslot_updates);
    pslot_update_slots(now);
}

/* ---- The take's flight control ---- */

/* The take's bank reset (d84c20) sets the flight control 0x2f4b828 from THIS client's input object. While the
 * slots' call site is re-pointed those three instructions are jumped over: the flight control keeps the
 * slot's own replayed state on every client, also in the takes X4 makes for its own player. */
#define PSLOT_FLAG_SITE 0xd84d9cu /* 48 8b 05 ..: mov rax,[rip+..]; the jump goes to d84db0 */
static const unsigned char pslot_flag_original[2] = {0x48, 0x8b}, pslot_flag_patched[2] = {0xeb, 0x12};
static int pslot_flag_installed;

/* ---- The lookup before the update ---- */

/* When X4's player has no PlayerController (slot 1 on foot, in a transition, dead) X4 skips its own update,
 * and the re-pointed call with it. So the lookup just before (9fe2a9) is re-pointed too: when it answers
 * nothing the slots' updates run right there, with the frame's time. The pass's fallback stays for another
 * image's site. */
/* UniverseFrameUpdate: call 9fc550 (X4's own player's PlayerController) */
#define PSLOT_LOOKUP_SITE 0x9fe2a9u
#define PSLOT_LOOKUP_RVA 0x9fc550u
#define PSLOT_LOOKUP_STUB 0xe0u /* on the slots' near page, after the kill guard's (0xc0) */
static unsigned char pslot_lookup_patched[5];
static int pslot_lookup_installed;
static volatile LONG64 pslot_lookup_empty;
static int pres_site_install(unsigned site, unsigned target, unsigned stub_offset, void *wrapper,
                             unsigned char patched[5]); /* players/slots/pilot_present.h */
static int pres_site_uninstall(unsigned site, unsigned target, const unsigned char patched[5]);
static void *pslot_lookup(void *key) {
    void *controller = pnat_fn.controller(key);
    if (!controller && pslot_frame_thread() && !pstk_scope_slot) {
        double now = 0;
        if (pnat_fn.time(&now)) {
            pslot_update_tick = stats.issued;
            InterlockedIncrement64(&pslot_lookup_empty);
            memcpy(&pslot_hook_now, &now, 8);
            pslot_update_slots(now);
        }
    }
    return controller;
}
