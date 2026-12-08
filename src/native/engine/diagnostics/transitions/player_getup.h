/* Get-up ledger: one claimed call of X4's own GetUp in a fixed fixture run, with every outcome counted.
 * It proved that a native stand-up can be issued once under lockstep and accounted for on both clients.
 * Use it only in the get-up fixture: the action at tick 30 of a 120-tick run, then status rows.
 * Turn on: native_gate_player_probe = 'agreed-getup' | 'diagnostic-getup' (off; excluded fixture key).
 * Limits: no hooks and no controller writes; any failure poisons the fixture for the rest of the run.
 * History: docs/native/history/player_getup.md */

/* Entry points (callers in diagnostics/transitions/ unless named).
 *   pgetup_configure(ledger, run, epoch)   player_getup_native.h, at configure (UI thread)
 *   pgetup_batch(ledger, ...)              diagnostics/transitions/lua/player_getup_lua.h, once per admitted tick (UI thread)
 *   pgetup_stop(ledger)                    core/gate.c at the stop
 *   pgetup_request(ledger)                 player_getup_native.h: is this thread inside the ledger's call
 * Self-contained: its C test compiles it alone. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_player_probe   excluded fixture key: 'agreed-getup' | 'diagnostic-getup'
 *   Stop reason: none. Status: diagnostics/transitions/lua/player_getup_lua.h formats the rows. */

#ifndef LOCKSTEP_PLAYER_GETUP_H
#define LOCKSTEP_PLAYER_GETUP_H
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>

/* ---- The ledger ---- */

#define PGETUP_TICK 30u  /* the tick whose input is the stand-up */
#define PGETUP_LAST 120u /* the run's last tick */
typedef bool (*pgetup_original)(void);
typedef int (*pgetup_guard)(void *, uint64_t, int);
/* One fixture run's ledger; its lock guards every field. */
typedef struct {
    SRWLOCK lock;
    char run[65];
    uint64_t epoch, processed;
    unsigned configured, closing, claimed, accepted;
    unsigned phase;
    uint64_t publication;
    uintptr_t published_controller;
    uint64_t calls, returns, unwinds, open, stop_open, failures;
} pgetup_ledger;
typedef struct pgetup_scope {
    struct pgetup_scope *parent;
    pgetup_ledger *ledger;
} pgetup_scope;
static _Thread_local pgetup_scope *pgetup_current; /* the ledger calls this thread is inside */

/* ---- Checks ---- */

/* 64 lowercase hex digits. */
static int pgetup_run(const char *run) {
    if (!run) {
        return 0;
    }
    for (unsigned i = 0; i < 64; i++) {
        if (!((run[i] >= '0' && run[i] <= '9') || (run[i] >= 'a' && run[i] <= 'f'))) {
            return 0;
        }
    }
    return !run[64];
}

/* ---- Configure and stop ---- */

/* 1 when the ledger is configured for run, now or before with the same run. */
static inline int pgetup_configure(pgetup_ledger *l, const char *run, uint64_t epoch) {
    if (!pgetup_run(run) || epoch != 1) {
        return 0;
    }
    int ok = 0;
    AcquireSRWLockExclusive(&l->lock);
    if (!l->closing && !l->configured) {
        memcpy(l->run, run, 65);
        l->epoch = epoch;
        l->configured = 1;
        ok = 1;
    } else if (l->configured && !l->closing) {
        ok = l->epoch == epoch && !strcmp(l->run, run);
    }
    ReleaseSRWLockExclusive(&l->lock);
    return ok;
}
static void pgetup_stop(pgetup_ledger *l) {
    AcquireSRWLockExclusive(&l->lock);
    l->closing = 1;
    if (l->open > l->stop_open) {
        l->stop_open = l->open;
    }
    ReleaseSRWLockExclusive(&l->lock);
}

/* ---- Who is asking ---- */

/* 1 when this thread is inside l's GetUp call. */
static uint64_t pgetup_request(pgetup_ledger *l) {
    return pgetup_current && pgetup_current->ledger == l ? 1 : 0;
}

/* ---- One batch ---- */

/* The fixture's input words: the stand-up at PGETUP_TICK, empty words otherwise. */
static int pgetup_words(uint64_t tick, const char *a, const char *b) {
    return tick >= 1 && tick <= PGETUP_LAST && a && b && !strcmp(b, "00000000") &&
           !strcmp(a, tick == PGETUP_TICK ? "87010000" : "00000000");
}
/* One admitted tick: the claim is written before X4's GetUp runs; every outcome is counted. */
static int pgetup_batch(pgetup_ledger *l, const char *run, uint64_t epoch, uint64_t tick, const char *a,
                        const char *b, pgetup_guard guard, void *user, pgetup_original original) {
    int action = tick == PGETUP_TICK, ok = 0;
    /* the guard only reads; any failure poisons the run, since a retry cannot repair an uncertain request */
    int preflight =
            pgetup_run(run) && pgetup_words(tick, a, b) && original && guard && guard(user, tick, action);
    AcquireSRWLockExclusive(&l->lock);
    if (!preflight || !l->configured || l->closing || l->failures || l->epoch != epoch ||
        strcmp(l->run, run) || tick != l->processed + 1 || (action && l->claimed)) {
        ++l->failures;
    } else {
        l->processed = tick;
        ok = 1;
        if (action) {
            l->claimed = 1;
            ++l->calls;
            ++l->open;
        }
    }
    ReleaseSRWLockExclusive(&l->lock);
    if (!ok || !action) {
        return ok;
    }
    pgetup_scope scope = {pgetup_current, l};
    pgetup_current = &scope;
    bool accepted = false;
    __try {
        accepted = original();
    } __finally {
        AcquireSRWLockExclusive(&l->lock);
        if (AbnormalTermination()) {
            ++l->unwinds;
            ++l->failures;
        } else {
            ++l->returns;
            l->accepted = accepted ? 1 : 0;
            if (!accepted) {
                ++l->failures;
            }
        }
        if (!l->open) {
            ++l->failures;
        } else {
            --l->open;
        }
        ok = !l->failures && !l->closing;
        ReleaseSRWLockExclusive(&l->lock);
        pgetup_current = scope.parent;
    }
    return ok;
}
#endif
