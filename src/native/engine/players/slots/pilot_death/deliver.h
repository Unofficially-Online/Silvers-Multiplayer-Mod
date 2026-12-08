/* Pilot death, part: X4's due events of a slot's player, delivered inside that slot's scope
 * (determinism/scripts/event_order.h asks here), and the due events nobody on that player listens for. */

/* ---- Due events in the slot's scope ---- */

/* X4's own deferred posts on a slot's player are due at X4's event phase, outside every scope. A due event
 * whose source is a seated slot's player is delivered inside that slot's scope. A scope open already answers
 * the slot with a minus sign: nothing to leave, still forwarded. One that cannot open: delivered as before,
 * counted.
 * Status: deliver=in/out/inside/unseated. */
static volatile LONG64 pvehk_delivered_scoped, pvehk_delivered_plain, pvehk_delivered_inside,
        pvehk_delivered_unseated;
static int pvehk_deliver_enter(void *source) {
    if (!source || !pvehk_events_more) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].player != (unsigned char *)source) {
            continue;
        }
        if (!pslots[k].seated) {
            InterlockedIncrement64(&pvehk_delivered_unseated);
            return 0;
        }
        if (pstk_scope_slot == k) {
            InterlockedIncrement64(&pvehk_delivered_inside);
            return -(int)k;
        }
        if (pslot_enter(k)) {
            InterlockedIncrement64(&pvehk_delivered_scoped);
            return (int)k;
        }
        InterlockedIncrement64(&pvehk_delivered_plain);
        return 0;
    }
    return 0;
}
static void pvehk_deliver_leave(int scope) {
    if (scope >= 2 && scope <= (int)PILOT_SLOTS && pstk_scope_slot == (unsigned)scope) {
        (void)pslot_leave((unsigned)scope);
    }
}
static void pvehk_deliver_forward(int scope, void *event, double time) {
    const int k = scope < 0 ? -scope : scope; /* minus: the scope was open already */
    if (k >= 2 && k <= (int)PILOT_SLOTS) {
        pvehk_forward((unsigned)k, event, time);
    }
}

/* ---- Due events nobody on the player listens for ---- */

/* X4's pass over the due events (0x99bb50) drops an event whose source has no listener of its type, so the
 * forward never saw it. For a seated slot's player, when player 1's object has listeners of the type, the
 * lookup answers an entry that is not empty and has nothing behind it: X4 batches the event and the forward
 * hands it on. Installed after the event order's pin of the whole pass, and only with it.
 * Status: due=installed/batched/why. */
#define PVEHK_DUE_SITE 0x99bcf6u
#define PVEHK_DUE_PIN 0x99bcdfu
#define PVEHK_DUE_PIN_SIZE 0x70u
#define PVEHK_DUE_PIN_SHA "845bcac9e15b207c9195c5ed42ddcdedc028d0649d0d18d3ebd2bb8711b66851"
#define PVEHK_DUE_STUB 0x500u /* on the slots' near page, after the area jobs' (0x4a0, 0x4c0) */
static __declspec(align(16)) unsigned char pvehk_due_fake[0x30];
static unsigned char pvehk_due_patched[5];
static int pvehk_due_installed;
static const char *pvehk_due_why = "-";
static volatile LONG64 pvehk_due_batched;
static int pvehk_due_none(unsigned char *entry) {
    unsigned char *begin = NULL, *end = NULL;
    return !entry || !read_local(entry + 8, &begin, 8) || !read_local(entry + 0x10, &end, 8) || begin == end;
}
static unsigned char *pvehk_due_lookup(unsigned char *source, unsigned type, unsigned char create) {
    typedef unsigned char *(*lookup_fn)(void *, unsigned, unsigned char);
    unsigned char *const entry =
            pvehk_forward_lookup_test
                    ? pvehk_forward_lookup_test(source, type)
                    : ((lookup_fn)(void *)(X4B(pnat_base, PVEHK_FWD_LOOKUP)))(source, type, create);
    unsigned char *const first = pslot_p1;
    if (!pvehk_forward_on || !source || !first || source == first) {
        return entry;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].player != source) {
            continue;
        }
        if (!pslots[k].seated || !pvehk_due_none(entry)) {
            break;
        }
        if (pvehk_due_none(
                    pvehk_forward_lookup_test
                            ? pvehk_forward_lookup_test(first, type)
                            : ((lookup_fn)(void *)(X4B(pnat_base, PVEHK_FWD_LOOKUP)))(first, type, 0))) {
            break;
        }
        void *behind = NULL, *begin = pvehk_due_fake, *end = pvehk_due_fake + 8;
        if (entry) {
            read_local(entry + 0x20, &behind, 8);
        }
        memset(pvehk_due_fake, 0, sizeof(pvehk_due_fake));
        memcpy(pvehk_due_fake + 8, &begin, 8);
        memcpy(pvehk_due_fake + 0x10, &end, 8);
        memcpy(pvehk_due_fake + 0x20, &behind, 8);
        InterlockedIncrement64(&pvehk_due_batched);
        return pvehk_due_fake;
    }
    return entry;
}
static void pvehk_due_install(void) {
    if (pvehk_due_installed) {
        return;
    }
    if (!InterlockedCompareExchange(&event_order_armed, 0, 0)) {
        pvehk_due_why = "event_order";
        return;
    }
    if (!pslot_page || !hash_ok(X4B(pnat_base, PVEHK_DUE_PIN), PVEHK_DUE_PIN_SIZE, PVEHK_DUE_PIN_SHA)) {
        pvehk_due_why = "pins";
        return;
    }
    if (!pres_site_install(PVEHK_DUE_SITE, PVEHK_FWD_LOOKUP, PVEHK_DUE_STUB, (void *)pvehk_due_lookup,
                           pvehk_due_patched)) {
        pvehk_due_why = "site";
        return;
    }
    pvehk_due_installed = 1;
    pvehk_due_why = "-";
}
static void pvehk_due_restore(void) {
    if (pvehk_due_installed && pres_site_uninstall(PVEHK_DUE_SITE, PVEHK_FWD_LOOKUP, pvehk_due_patched)) {
        pvehk_due_installed = 0;
    }
}
