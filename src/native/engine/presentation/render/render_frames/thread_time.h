/* MoveWorker synchronizes its clock even on render-only frames. That erases the last step for
 * the pathing kick, which runs before the next synchronization. Restore just the erased word. */
#include "x4/tls.h"

static double rf_tls_last;
static int rf_tls_set;
static uint64_t rf_tls_steps, rf_tls_fixed;

static double rf_tls_previous(double now, double previous, double last, int set) {
    return set && previous == now && last < now && now - last < RF_TLS_SPAN ? last : previous;
}

static void rf_tls_step_at(unsigned char *tls) {
    if (!rf_fps || !tls) {
        return;
    }
    double now, previous;
    memcpy(&now, tls + RF_TLS_TIME, 8);
    memcpy(&previous, tls + RF_TLS_PREVIOUS, 8);
    const double want = rf_tls_previous(now, previous, rf_tls_last, rf_tls_set);
    ++rf_tls_steps;
    if (memcmp(&want, &previous, 8)) {
        memcpy(tls + RF_TLS_PREVIOUS, &want, 8);
        ++rf_tls_fixed;
    }
    rf_tls_last = now;
    rf_tls_set = 1;
}

static void rf_tls_step(void) {
    rf_tls_step_at(gate_tls_self());
}
