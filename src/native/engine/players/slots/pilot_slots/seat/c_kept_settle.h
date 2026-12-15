/* Shared by the two starting seat implementations. X4 lookup and refresh run under the same SEH guard. */
static pslot_nav_refresh_fn pslot_nav_refresh_test;   /* tests: X4's refresh */
static double *pslot_nav_time_test;                   /* tests: the thread's time */
static const volatile uint32_t *pslot_nav_bank_test;  /* tests: the read bank */
static const unsigned char *pslot_nav_vtable_test;    /* tests: the NavigationController's vtable */
/* Read thread time outside the SEH block. Keeping NtCurrentTeb out of the Clang funclet avoids
 * an unresolved inline reference on MinGW. */
static __attribute__((noinline)) const double *pslot_nav_thread_time(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return slots && slots[0] ? (const double *)((unsigned char *)slots[0] + 0x300) : NULL;
}
static void pslot_nav_settle(unsigned k) {
    unsigned char *ship = pilot_slots[k - 1].object, *controller = NULL;
    if (!pslot_seat_settle) {
        return;
    }
    int result = 0;
    __try {
        const unsigned char *nav = pslot_nav_vtable_test ? pslot_nav_vtable_test : X4P(PATH_DET_NAV_VTABLE);
        const volatile uint32_t *bank = pslot_nav_bank_test
                                                ? pslot_nav_bank_test
                                                : (const volatile uint32_t *)(X4P(PATH_DET_READ_BANK));
        pslot_nav_refresh_fn refresh = pslot_nav_refresh_test
                                               ? pslot_nav_refresh_test
                                               : (pslot_nav_refresh_fn)(void *)(X4P(PATH_DET_REFRESH));
        double now = 0.0;
        const double *time = pslot_nav_time_test;
        if (!time) {
            time = pslot_nav_thread_time();
        }
        const unsigned char *vtable = NULL;
        if (ship && time && read_local(ship + PSLOT_NAV_CONTROLLER, &controller, 8) && controller &&
            read_local(controller, &vtable, 8) && vtable == nav) {
            now = *time;
            result = pslot_nav_settle_at(controller, now, *bank, refresh);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        result = 0;
    }
    if (result) {
        InterlockedIncrement64(&pslot_settled);
    } else {
        InterlockedIncrement64(&pslot_settle_left);
    }
    if (result == 2) {
        InterlockedIncrement64(&pslot_settle_restamped);
    }
}
