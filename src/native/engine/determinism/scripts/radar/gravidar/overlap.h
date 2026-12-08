/* Gravidar, part: the overlap, the radar pass beside the pathing pass. */

/* Where the publish is. 'early': where the gated frame publishes. 'pass': right before the pathing release.
 * 'before' and 'after' (diagnostic): at the pass point, the two passes in a fixed order. 'shadow': at the
 * pass point, the worker lock held over the publish so the pass starts once the shadow window is open. Every
 * mode joins the radar pass right after the pathing join. */
enum {
    GRAVIDAR_OVERLAP_OFF,
    GRAVIDAR_OVERLAP_EARLY,
    GRAVIDAR_OVERLAP_PASS,
    GRAVIDAR_OVERLAP_BEFORE,
    GRAVIDAR_OVERLAP_AFTER,
    GRAVIDAR_OVERLAP_SHADOW
};
#define GRAVIDAR_OVERLAP_AT_PASS(mode) ((mode) >= GRAVIDAR_OVERLAP_PASS && (mode) <= GRAVIDAR_OVERLAP_SHADOW)
static int gshadow_install(void);
static void gshadow_restore(void);
static void gshadow_window_open(void);
static void gshadow_window_close(void);
static void gshadow_cow(void *unit);
static int gshadow_status(char *out, size_t capacity);
static void gshadow_verify(void *worker);   /* determinism/scripts/radar/gravidar_shadow.h */
static int gscan_status(char *out, size_t capacity);
static void gplay_kick(void *worker);
static void gplay_done(void);
/* gravidar_players.h: every player's sector in every pass. */
static void gplay_restore(void);
static volatile LONG gravidar_overlap;
static int gravidar_pending; /* a kicked pass not joined yet (MoveWorker) */
/* native_gate_gravidar_first (candidate, excluded): the modes at the pass point publish before the route
 * calculator's first drain instead of after it, still after every pre-release module. */
static volatile LONG gravidar_first;
static CRITICAL_SECTION *gravidar_held; /* 'after': the worker lock held over the pathing pass (MoveWorker) */
static uint64_t gravidar_overlap_kicks, gravidar_overlap_joins, gravidar_overlap_wait_us,
        gravidar_overlap_sum_wait_us, gravidar_overlap_idle;
static int gravidar_kick(gravidar_publish_fn original, void *worker, unsigned timeout) {
    if (!gravidar_wait(worker, timeout) || !gravidar_thread_prepare()) {
        return 0;
    }
    InterlockedExchange(&gravidar_in_frame, 1);
    int ok = 0;
    __try {
        original(worker, 0);
        ++gravidar_frames;
        ++gravidar_overlap_kicks;
        gravidar_pending = 1;
        ok = 1;
    } __finally {
        if (AbnormalTermination()) {
            InterlockedIncrement64(&gravidar_failures);
            InterlockedExchange(&gravidar_in_frame, 0);
        }
    }
    return ok;
}
/* After the pathing join: the kicked pass done (1), or nothing kicked (1); 0 on a timeout or a changed
 * worker. */
static int gravidar_join(void *worker, unsigned timeout) {
    if (!gravidar_pending) {
        return 1;
    }
    LARGE_INTEGER a, b, f;
    QueryPerformanceCounter(&a);
    unsigned char ready = *(volatile unsigned char *)((unsigned char *)worker + 0x6988);
    int ok = gravidar_wait(worker, timeout);
    QueryPerformanceCounter(&b);
    QueryPerformanceFrequency(&f);
    gravidar_overlap_wait_us = f.QuadPart ? (uint64_t)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart) : 0;
    gravidar_overlap_sum_wait_us += gravidar_overlap_wait_us;
    gravidar_overlap_idle += ready == 1;
    gravidar_pending = 0;
    InterlockedExchange(&gravidar_in_frame, 0);
    ++gravidar_overlap_joins;
    if (ok) {
        gplay_done();
    }
    if (ok) {
        gshadow_verify(worker); /* 'shadow': its copies against the units, both passes over (diagnostic) */
    }
    return ok;
}
/* At the pass point (path_release): 'pass' kicks; 'before' kicks and joins; 'after' takes the worker lock
 * once the worker is idle, then kicks (the publish takes the same lock again on this thread). 0 on any
 * refusal (nothing held then). 'shadow' holds the worker lock over the publish only: the woken pass waits at
 * Run's first lock until the window is open. */
static int gravidar_pass_kick(int mode, gravidar_publish_fn original, void *worker, unsigned timeout) {
    if (mode == GRAVIDAR_OVERLAP_SHADOW) {
        if (!gravidar_wait(worker, timeout)) {
            return 0;
        }
        CRITICAL_SECTION *lock = (CRITICAL_SECTION *)((unsigned char *)worker + 0x6960);
        EnterCriticalSection(lock);
        const int ok = gravidar_kick(original, worker, timeout);
        /* The woken pass waits for this lock. */
        if (ok) {
            gplay_kick(worker);
            gshadow_window_open();
        }
        LeaveCriticalSection(lock);
        return ok;
    }
    if (mode == GRAVIDAR_OVERLAP_AFTER) {
        if (!gravidar_wait(worker, timeout)) {
            return 0;
        }
        gravidar_held = (CRITICAL_SECTION *)((unsigned char *)worker + 0x6960);
        EnterCriticalSection(gravidar_held);
    }
    if (!gravidar_kick(original, worker, timeout)) {
        if (gravidar_held) {
            CRITICAL_SECTION *held = gravidar_held;
            gravidar_held = NULL;
            LeaveCriticalSection(held);
        }
        return 0;
    }
    return mode == GRAVIDAR_OVERLAP_BEFORE ? gravidar_join(worker, timeout) : 1;
}
/* 'after': the pathing pass joined (or abandoned), the Gravidar thread may run its pass. 'shadow': the window
 * closes. */
static void gravidar_hold_end(void) {
    if (gravidar_held) {
        CRITICAL_SECTION *held = gravidar_held;
        gravidar_held = NULL;
        LeaveCriticalSection(held);
    }
    gshadow_window_close();
}
/* 'early', 'pass', 'before', 'after' or 'shadow' (a NULL text: 'early', the key's first meaning); 0 for
 * anything else. */
static int gravidar_overlap_mode_of(const char *text, size_t length) {
    if (!text) {
        return GRAVIDAR_OVERLAP_EARLY;
    }
    if (length == 5 && !memcmp(text, "early", 5)) {
        return GRAVIDAR_OVERLAP_EARLY;
    }
    if (length == 4 && !memcmp(text, "pass", 4)) {
        return GRAVIDAR_OVERLAP_PASS;
    }
    if (length == 6 && !memcmp(text, "before", 6)) {
        return GRAVIDAR_OVERLAP_BEFORE;
    }
    if (length == 5 && !memcmp(text, "after", 5)) {
        return GRAVIDAR_OVERLAP_AFTER;
    }
    if (length == 6 && !memcmp(text, "shadow", 6)) {
        return GRAVIDAR_OVERLAP_SHADOW;
    }
    return GRAVIDAR_OVERLAP_OFF;
}
static int gravidar_overlap_arm(int mode) {
    if ((mode != GRAVIDAR_OVERLAP_EARLY && !GRAVIDAR_OVERLAP_AT_PASS(mode)) || !gravidar_installed ||
        !stats.active || stats.issued) {
        return 0;
    }
    if (mode == GRAVIDAR_OVERLAP_SHADOW && !gshadow_install()) {
        return 0;
    }
    InterlockedExchange(&gravidar_overlap, mode);
    return 1;
}
/* With gate.gravidar_overlap(mode,'first'): after the mode is armed. */
static int gravidar_first_arm(void) {
    if (!GRAVIDAR_OVERLAP_AT_PASS(InterlockedCompareExchange(&gravidar_overlap, 0, 0)) || !stats.active ||
        stats.issued) {
        return 0;
    }
    InterlockedExchange(&gravidar_first, 1);
    return 1;
}
static int gravidar_overlap_status(char *out, size_t capacity) {
    const LONG mode = InterlockedCompareExchange(&gravidar_overlap, 0, 0);
    const char *mode_name = mode == GRAVIDAR_OVERLAP_PASS     ? "pass"
                            : mode == GRAVIDAR_OVERLAP_EARLY  ? "early"
                            : mode == GRAVIDAR_OVERLAP_BEFORE ? "before"
                            : mode == GRAVIDAR_OVERLAP_AFTER  ? "after"
                            : mode == GRAVIDAR_OVERLAP_SHADOW ? "shadow"
                                                              : "off";
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", mode);
    status_text(&row, "mode", mode_name);
    status_int(&row, "pending", gravidar_pending);
    status_u64(&row, "kicks", gravidar_overlap_kicks);
    status_u64(&row, "joins", gravidar_overlap_joins);
    status_u64(&row, "wait_us", gravidar_overlap_wait_us);
    status_u64(&row, "sum_wait_us", gravidar_overlap_sum_wait_us);
    status_u64(&row, "idle", gravidar_overlap_idle);
    if (!status_fits(&row)) {
        return 0;
    }
    /* the shadow's and the scan's tails: their own functions write them at the row's end */
    if (mode == GRAVIDAR_OVERLAP_SHADOW) {
        const int written = gshadow_status(status_at(&row), status_room(&row));
        if (!written) {
            return 0;
        }
        status_counted(&row, written);
    }
    const int scanned = gscan_status(status_at(&row), status_room(&row));
    if (scanned < 0) {
        return 0;
    }
    status_counted(&row, scanned);
    if (gravidar_first) {
        status_text(&row, "first", "1");
    }
    return status_end(&row);
}
