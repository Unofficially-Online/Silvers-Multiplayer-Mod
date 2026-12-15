/* Pilot death, part: what X4 posts at once on a slot's player, for the scripts nobody owns
 * (native_gate_shared_kinds). */

/* ---- Immediate posts on a slot's player ---- */

/* Four kinds X4 posts at once (signalled, inventory added and removed, relation changed) reached only P_k's
 * own listeners. PostEvent's immediate path ends in one call (0x99a514), which is answered: for these kinds
 * on slot k's player the event goes to player 1's listeners nobody owns first, inside slot k's scope, then
 * X4's call runs. And event.object: once a cue's object condition passed on player 1's object inside the
 * forward, event.object becomes slot k's counterpart (a vtable-slot patch of Scripts::ObjectEventCondition's
 * check).
 * Status: kinds=now/objcond/forwarded/unscoped/rewritten (in mission_owners' row). */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_NOW_SITE 0x99a514u /* PostEvent's immediate path: call 0x99c740 */
#define PVEHK_NOW_QUEUE 0x99c740u /* the observers' hand-over; frees an immediate event */
#endif
/* on the slots' near page */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_NOW_STUB 0x560u
#define PVEHK_NOW_PIN 0x99a3f0u /* EventSource::PostEvent */
#define PVEHK_NOW_PIN_SIZE 0x327u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_NOW_PIN_SHA "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_NOW_KINDS 5u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: kinds.rs NOW_KINDS (the shell defines it) */
/* ObjectSignalled, InventoryWaresAdded, InventoryWaresRemoved, RelationChanged, PlayerInteraction. */
static const unsigned pvehk_now_kinds[PVEHK_NOW_KINDS] = {
        X4_RVA_OBJECT_SIGNALLED_EVENT_VTABLE, X4_RVA_INVENTORY_WARES_ADDED_EVENT_VTABLE,
        X4_RVA_INVENTORY_WARES_REMOVED_EVENT_VTABLE, X4_RVA_RELATION_CHANGED_EVENT_VTABLE,
        PVEHK_FWD_ANSWER_EVENT};
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_OBJCOND_VT 0x2c09c50u /* Scripts::ObjectEventCondition::vftable */
#define PVEHK_OBJCOND_SLOT 3u
#define PVEHK_OBJCOND_CHECK 0xc51c00u /* its check(condition, cue's event, values, context) */
#define PVEHK_OBJCOND_CHECK_SIZE 0xe7u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_OBJCOND_CHECK_SHA "203f0930653cce3ce623b786b99447545954ad2469009318f4ed4826081c7ab2"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_VALUE_COMPONENT 0xau /* an MD value's type: a component, its ID at +8 */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
typedef void (*pvehk_now_fn)(void *, void *, void *, double, unsigned char);
typedef unsigned char (*pvehk_objcond_fn)(void *, unsigned char *, void *, void *);
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static unsigned char pvehk_now_patched[5];
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_now_installed;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static volatile LONG64 pvehk_now_forwarded, pvehk_now_unscoped, pvehk_object_rewritten;
#endif
/* tests: in place of X4's call and of X4's check */
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static pvehk_now_fn pvehk_now_queue_test;
static pvehk_objcond_fn pvehk_objcond_check_test;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (kinds.rs) */
static int pvehk_now_kind(const unsigned char *event) {
    void *vt = NULL;
    if (!event || !read_local(event, &vt, 8) || !vt) {
        return 0;
    }
    for (unsigned i = 0; i < PVEHK_NOW_KINDS; i++) {
        if (vt == (void *)(X4B(pnat_base, pvehk_now_kinds[i]))) {
            return 1;
        }
    }
    return 0;
}
static void pvehk_now_queue(unsigned char *source, unsigned char *event, void *entry, double time,
                            unsigned char flag) {
    if (pvehk_now_installed && pvehk_forward_on && source && pslot_p1 && source != pslot_p1 &&
        GetCurrentThreadId() == ui_thread && pvehk_now_kind(event)) {
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            if (pslots[k].player != source) {
                continue;
            }
            const int entered = pvehk_place_enter(k);
            if (pstk_scope_slot == k) {
                pvehk_forward(k, event, time);
                InterlockedIncrement64(&pvehk_now_forwarded);
            } else {
                InterlockedIncrement64(&pvehk_now_unscoped);
            }
            if (entered) {
                (void)pslot_leave(k);
            }
            break;
        }
    }
    (pvehk_now_queue_test ? pvehk_now_queue_test : (pvehk_now_fn)(void *)(X4B(pnat_base, PVEHK_NOW_QUEUE)))(
            source, event, entry, time, flag);
}
static unsigned char pvehk_objcond_check(void *condition, unsigned char *event, void *values, void *context) {
    const unsigned char answer =
            (pvehk_objcond_check_test ? pvehk_objcond_check_test
                                      : (pvehk_objcond_fn)(void *)(X4B(pnat_base, PVEHK_OBJCOND_CHECK)))(
                    condition, event, values, context);
    if (answer && event && event == pvehk_object_event && pvehk_object_to &&
        GetCurrentThreadId() == ui_thread) {
        uint32_t type = 0;
        uint64_t id = 0;
        if (read_local(event + 8, &type, 4) && type == PVEHK_VALUE_COMPONENT &&
            read_local(event + 0x10, &id, 8) && id == pvehk_object_from) {
            memcpy(event + 0x10, &pvehk_object_to, 8);
            InterlockedIncrement64(&pvehk_object_rewritten);
        }
    }
    return answer;
}
static int pvehk_objcond_swap(void *expected, void *value) {
    unsigned char *const slot = X4B(pnat_base, PVEHK_OBJCOND_VT) + 8u * PVEHK_OBJCOND_SLOT;
    DWORD old, ignored;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    const LONG64 was = InterlockedCompareExchange64((volatile LONG64 *)slot, (LONG64)(uintptr_t)value,
                                                    (LONG64)(uintptr_t)expected);
    VirtualProtect(slot, 8, old, &ignored);
    return was == (LONG64)(uintptr_t)expected;
}
#endif
/* why gate.shared_kinds(1) refused (the probe's ERROR row), "-" armed */
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const char *pvehk_kinds_why = "off";
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (kinds.rs) */
static void pvehk_now_install(void) {
    if (pvehk_now_installed) {
        return;
    }
    if (!pvehk_forward_on) {
        pvehk_kinds_why = "forward";
        return;
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        pvehk_kinds_why = "page";
        return;
    } /* before the first tick: maybe not taken yet */
    if (!hash_ok(X4B(pnat_base, PVEHK_NOW_PIN), PVEHK_NOW_PIN_SIZE, PVEHK_NOW_PIN_SHA)) {
        pvehk_kinds_why = "post_pin";
        return;
    }
    if (pres_site_install(PVEHK_NOW_SITE, PVEHK_NOW_QUEUE, PVEHK_NOW_STUB, (void *)pvehk_now_queue,
                          pvehk_now_patched)) {
        pvehk_now_installed = 1;
    } else {
        pvehk_kinds_why = X4B(pnat_base, PVEHK_NOW_SITE)[0] != 0xe8 ? "post_site_not_call" : "post_site";
    }
}
/* While the call is ours, other modules' pins over PostEvent read X4's bytes (core/gate.c fp_patch_view). */
static int pvehk_now_overlaps(const void *source, size_t bytes) {
    const unsigned char *s = source, *p;
    if (!pvehk_now_installed || !pnat_base) {
        return 0;
    }
    p = X4B(pnat_base, PVEHK_NOW_SITE);
    return p < s + bytes && p + 5 > s;
}
static void pvehk_now_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!pvehk_now_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *s = source, *p = X4B(pnat_base, PVEHK_NOW_SITE);
    unsigned char original[5] = {0xe8, 0, 0, 0, 0};
    const int32_t rel = (int32_t)((intptr_t)(X4B(pnat_base, PVEHK_NOW_QUEUE)) - (intptr_t)(p + 5));
    memcpy(original + 1, &rel, 4);
    for (unsigned j = 0; j < 5; j++) {
        if (p + j >= s && p + j < s + bytes) {
            ((unsigned char *)copy)[p + j - s] = original[j];
        }
    }
}
static void pvehk_now_restore(void) {
    if (pvehk_now_installed && pres_site_uninstall(PVEHK_NOW_SITE, PVEHK_NOW_QUEUE, pvehk_now_patched)) {
        pvehk_now_installed = 0;
    }
}
static void pvehk_objcond_install(void) {
    if (pvehk_objcond_installed) {
        return;
    }
    if (!pvehk_forward_on) {
        pvehk_kinds_why = "forward";
        return;
    }
    if (!hash_ok(X4B(pnat_base, PVEHK_OBJCOND_CHECK), PVEHK_OBJCOND_CHECK_SIZE, PVEHK_OBJCOND_CHECK_SHA)) {
        pvehk_kinds_why = "condition_pin";
        return;
    }
    if (pvehk_objcond_swap(X4B(pnat_base, PVEHK_OBJCOND_CHECK), (void *)pvehk_objcond_check)) {
        pvehk_objcond_installed = 1;
    } else {
        pvehk_kinds_why = "condition_slot";
    }
}
static void pvehk_objcond_restore(void) {
    if (pvehk_objcond_installed &&
        pvehk_objcond_swap((void *)pvehk_objcond_check, X4B(pnat_base, PVEHK_OBJCOND_CHECK))) {
        pvehk_objcond_installed = 0;
    }
    pvehk_object_event = NULL;
}
/* gate.shared_kinds(1): before the first tick, with the forward armed (native_gate_shared_kinds); 1: both are
 * ours. */
static int pvehk_kinds_arm(void) {
    if (!pvehk_forward_on) {
        pvehk_kinds_why = "forward";
        return 0;
    }
    if (!stats.active || stats.issued) {
        pvehk_kinds_why = "not_before_first_tick";
        return 0;
    }
    if (GetCurrentThreadId() != ui_thread) {
        pvehk_kinds_why = "thread";
        return 0;
    }
    pvehk_now_install();
    pvehk_objcond_install();
    if (pvehk_now_installed && pvehk_objcond_installed) {
        pvehk_kinds_why = "-";
        return 1;
    }
    pvehk_now_restore();
    pvehk_objcond_restore();
    return 0;
}
static int pvehk_kinds_status(char *out, size_t capacity) {
    const int n = snprintf(out, capacity, " kinds=%d/%d/%lld/%lld/%lld", pvehk_now_installed,
                           pvehk_objcond_installed, (long long)pvehk_now_forwarded,
                           (long long)pvehk_now_unscoped, (long long)pvehk_object_rewritten);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
#endif
