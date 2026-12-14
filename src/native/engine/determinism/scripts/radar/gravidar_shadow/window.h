/* Gravidar shadow, part: the window from the publish to the pathing join, and the hooks that copy or read in
 * it. */

/* A hook's way in: 1 inside an open window (the close waits for it to leave). */
static int gshadow_enter(void) {
    if (!*(volatile LONG *)&gshadow_open) {
        return 0;
    }
    InterlockedIncrement(&gshadow_active);
    if (InterlockedCompareExchange(&gshadow_open, 0, 0)) {
        return 1;
    }
    InterlockedDecrement(&gshadow_active);
    return 0;
}
static void gshadow_leave(void) {
    InterlockedDecrement(&gshadow_active);
}
static void gshadow_fail(void) {
    InterlockedIncrement64(&gshadow_failures);
    InterlockedIncrement64(&gravidar_failures);
}
