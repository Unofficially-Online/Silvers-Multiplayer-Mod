/* Pilot teleport, part: the undock key on foot: X4's TeleportTo for slot k's player to its own ship docked
 * under the container it stands in. */

/* ---- The undock key on foot ---- */

typedef unsigned char (*ptele_teleport_fn)(void *, void *, unsigned char, unsigned char, unsigned char,
                                           unsigned char, double, void *, void *, unsigned char);
typedef int (*ptele_may_fn)(void *, void *, unsigned char, unsigned char);
typedef void (*ptele_notice_fn)(void *, unsigned, unsigned, unsigned, void *);
static ptele_teleport_fn ptele_teleport_to; /* the image's at the arming, a test's */
static ptele_may_fn ptele_may;
static ptele_notice_fn ptele_notice;
static volatile LONG64 ptele_keys, ptele_keys_moved, ptele_keys_none, ptele_keys_refused, ptele_keys_busy;
/* The first container (class 0x6f) from a component up, the component itself included. */
static unsigned char *ptele_container(unsigned char *c) {
    for (unsigned depth = 0; c && depth < 16; depth++) {
        void **vt = NULL;
        unsigned char is = 0;
        int fault = 0;
        if (!read_local(c, &vt, 8) || !vt) {
            return NULL;
        }
        __try {
            is = ((unsigned char (*)(void *, int))vt[0x11e8 / 8])(c, 0x6f);
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            fault = 1;
        }
        if (fault) {
            return NULL;
        }
        if (is) {
            return c;
        }
        if (!read_local(c + 0x70, &c, 8)) {
            return NULL;
        }
    }
    return NULL;
}
static int ptele_below(const unsigned char *c, const unsigned char *above) {
    for (unsigned depth = 0; c && depth < 16; depth++) {
        if (c == above) {
            return 1;
        }
        if (!read_local(c + 0x70, &c, 8)) {
            return 0;
        }
    }
    return 0;
}
/* Slot k's UNDOCK on foot, from its replayed record (pilot_death.h pvehk_home_key, in slot k's scope or
 * none): 1 always (the key is this module's). */
static int ptele_undock_key(unsigned k) {
    pslot_slot *s = &pslots[k];
    unsigned char *conversation = NULL;
    int state = 1, may = 0, fault = 0;
    double now = 0;
    InterlockedIncrement64(&ptele_keys);
    if (!ptele_armed || !ptele_installed || ptele_failed || !ptele_teleport_to || !ptele_may || !s->seated ||
        !s->walking || !s->player || pilot_slots[k - 1].dead || !pnat_fn.time || !pnat_fn.time(&now)) {
        InterlockedIncrement64(&ptele_keys_none);
        return 1;
    }
    if (read_local(X4B(pnat_base, PFSLOT_CONVERSATION), &conversation, 8) && conversation &&
        read_local(conversation + 0x1a0, &state, 4) && state != 1) {
        InterlockedIncrement64(&ptele_keys_busy);
        return 1;
    }
    unsigned char *container = ptele_container(pslot_at(s)), *ship = s->ship;
    if (!container || !ship || !ptele_below(ship, container)) {
        InterlockedIncrement64(&ptele_keys_none);
        return 1; /* X4: nothing */
    }
    const int own = pstk_scope_slot == k;
    if (!own && (pstk_scope_slot || !pslot_enter(k))) {
        InterlockedIncrement64(&ptele_keys_refused);
        return 1;
    }
    __try {
        may = ptele_may(s->player, ship, 0, 1);
        if (may == 1) {
            /* the notice: client k's own UI only */
            if ((pstk_capture_slot ? pstk_capture_slot : 1u) == k && ptele_notice) {
                ptele_notice(*(void **)(X4B(pnat_base, PTELE_NOTICE_OWNER)), 0xd3u, 8u, 0x4du,
                             X4B(pnat_base, PTELE_NOTICE_DATA));
            }
            (void)ptele_teleport_to(s->player, ship, 0, 1, 0, 1, now, NULL, NULL, 0);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (!own && !pslot_leave(k)) {
        (void)ptele_fail(pslot_leave_named("undock_leave"));
    }
    if (fault) {
        (void)ptele_fail("undock_fault");
        return 1;
    }
    InterlockedIncrement64(may == 1 ? &ptele_keys_moved : &ptele_keys_refused);
    return 1;
}
