/* Gravidar, part: the worker's wait, the radar thread's clock and word, and the gated frame. */

#include "determinism/scripts/radar/gravidar/c_kept.h"

/* ---- The radar thread's clock and word ---- */

static volatile LONG gravidar_key_all, gravidar_time_sync;
static uint64_t *volatile gravidar_thread_rng;
static unsigned char *gravidar_thread_slot;
/* A gate copy after a successful clock reset may still see the prior world's thread slot. */
static int gravidar_again_reused;
static uint64_t gravidar_time_again;
static uint64_t gravidar_time_syncs, gravidar_time_stale;
static volatile LONG64 gravidar_time_failures;
#define GRAVIDAR_TIME_LOCK X4_RVA_TIMER_BASE_LOCK
#define GRAVIDAR_TIME_GLOBAL X4_RVA_TIMER_GAME_TIME
/* The idle worker's thread: its RNG word keyed and its game time synced for the pass (gravidar_frame,
 * gravidar_kick). */
static int gravidar_thread_prepare(void) {
    if ((gravidar_key_all || gravidar_time_sync) && !gravidar_thread_slot) {
        gravidar_thread_slot = gravidar_find_slot();
        if (!gravidar_thread_slot) {
            InterlockedIncrement64(&gravidar_time_failures);
            return 0;
        }
        if (!gravidar_thread_rng) {
            gravidar_thread_rng = (uint64_t *)(gravidar_thread_slot + X4_OFF_THREAD_STATE_RNG_STATE);
        }
    }
    /* The worker reported ready: its thread is idle, so its TLS copies can be written. */
    if (gravidar_key_all && gravidar_thread_rng) {
        *gravidar_thread_rng = lockstep_seed(0x4752415646524d45ULL, stats.issued, 0, 0, 0, 0);
    }
    if (gravidar_time_sync) {
        CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(GRAVIDAR_TIME_LOCK));
        double now, before;
        EnterCriticalSection(lock);
        now = *(double *)(X4P(GRAVIDAR_TIME_GLOBAL));
        LeaveCriticalSection(lock);
        memcpy(&before, gravidar_thread_slot + 0x300, 8);
        if (isfinite(now) && now < before && gravidar_again_reused && !gravidar_time_syncs &&
            !gravidar_time_again) {
            before = 0.0;
            ++gravidar_time_again;
        }
        if (!isfinite(now) || now < before) {
            InterlockedIncrement64(&gravidar_time_failures);
            return 0;
        }
        if (before != now) {
            ++gravidar_time_stale;
        }
        memcpy(gravidar_thread_slot + X4_OFF_THREAD_GAME_TIME_PREVIOUS, &before, 8);
        memcpy(gravidar_thread_slot + 0x300, &now, 8);
        ++gravidar_time_syncs;
    }
    return 1;
}

/* ---- The gated frame ---- */

static int gravidar_frame(gravidar_publish_fn original, void *worker, unsigned timeout) {
    if (!gravidar_wait(worker, timeout) || !gravidar_thread_prepare()) {
        return 0;
    }
    LONG previous = InterlockedExchange(&gravidar_in_frame, 1);
    int ok = 0;
    __try {
        original(worker, 0);
        ++gravidar_frames;
        ok = gravidar_wait(worker, timeout);
    } __finally {
        DWORD error = GetLastError();
        InterlockedExchange(&gravidar_in_frame, previous);
        if (AbnormalTermination()) {
            InterlockedIncrement64(&gravidar_failures);
        }
        SetLastError(error);
    }
    return ok;
}
