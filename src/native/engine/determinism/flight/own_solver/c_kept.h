/* Own solver, kept C part: the commands of the steps after a replay's start, by own_predict's records
 * and command model (presentation/render/own_predict.h's types opred_slot, opred_entry, pstk_record and
 * opred_command). It stays C until own_predict is Rust; the Rust osolv_frame calls it by this name.
 * Included by rows.h (C) or by rust.h. */

/* u[0]: the commands as recorded; u[1]: as the command model has them; ready[i]: u[i] holds every step. */
static void osolv_commands(opred_slot *p, const opred_entry *base, uint64_t from, unsigned h,
                           double u[2][OPRED_HORIZON_MAX][OPRED_CHANNELS], int ready[2]) {
    ready[0] = 1;
    ready[1] = osolv_held[from % OSOLV_RING].tick == from;
    unsigned differ = p->sums_differ;
    const int sums = opred_sums(&osolv_held[from % OSOLV_RING].held, base->u, &differ);
    opred_held held = osolv_held[from % OSOLV_RING].held;
    double prev[OPRED_CHANNELS], phi[OPRED_FEATURES];
    memcpy(prev, base->u, sizeof(prev));
    for (unsigned k = 0; k < h; k++) {
        const opred_entry *e = &p->ring[(from + 1u + k) % OPRED_RING];
        pstk_record r;
        if (e->tick == from + 1u + k && e->u_valid) {
            memcpy(u[0][k], e->u, sizeof(u[0][k]));
        } else {
            ready[0] = 0;
        }
        if (opred_record_applied(stats.slot, from + 1u + k, &r)) {
            opred_fold(&held, &r, NULL, NULL);
        }
        opred_features(&held, phi);
        opred_command_step(&p->cmd, prev, phi, u[1][k]);
        memcpy(prev, u[1][k], sizeof(prev));
        opred_mouse(&osolv_held[from % OSOLV_RING].held, base->u, &held, sums, u[1][k]);
    }
}
