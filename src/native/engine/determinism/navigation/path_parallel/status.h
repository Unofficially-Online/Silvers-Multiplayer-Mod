/* Parallel pathing, part: the status row. */

/* ---- Status ---- */

/* " keyed=P:period:full:spliced turns=full/us,.. alt=P:passes:full:us:max,.." (nothing while off). */
static size_t ppar_keyed_status(char *out, size_t capacity) {
    out[0] = 0;
    if (!ppar_keyed && !ppar_alts) {
        return 0;
    }
    status_row row = status_continue(out, capacity);
    status_key(&row, "keyed");
    status_append_uint(&row, ppar_keyed);
    status_append_text(&row, ":");
    status_append_uint(&row, ppar_now);
    status_append_text(&row, ":");
    status_append_uint(&row, ppar_last_full);
    status_append_text(&row, ":");
    status_append_uint(&row, ppar_spliced);
    status_key(&row, "turns");
    for (unsigned i = 0; i < ppar_now && i < PPAR_KEYED_MAX; i++) {
        if (i) {
            status_append_text(&row, ",");
        }
        status_append_uint(&row, ppar_turn_full[i]);
        status_append_text(&row, "/");
        status_append_u64(&row, ppar_turn_us[i]);
    }
    status_key(&row, "alt");
    for (unsigned i = 0; i < (ppar_alts ? ppar_alts : 1u); i++) {
        const uint64_t p = ppar_alt_passes[i] ? ppar_alt_passes[i] : 1u;
        if (i) {
            status_append_text(&row, ",");
        }
        status_append_uint(&row, ppar_alts ? ppar_alt[i] : ppar_keyed);
        status_append_text(&row, ":");
        status_append_u64(&row, ppar_alt_passes[i]);
        status_append_text(&row, ":");
        status_append_u64(&row, ppar_alt_full[i] / p);
        status_append_text(&row, ":");
        status_append_u64(&row, ppar_alt_us[i] / p);
        status_append_text(&row, ":");
        status_append_u64(&row, ppar_alt_max[i]);
    }
    return (size_t)status_end(&row);
}
static int ppar_status(char *out, size_t capacity) {
    char keyed[512];
    ppar_keyed_status(keyed, sizeof(keyed));
    char dock[256];
    if (pdock_status(dock, sizeof(dock)) <= 0) {
        dock[0] = 0;
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", ppar_active);
    status_int(&row, "installed", ppar_installed);
    status_int(&row, "wait", ppar_wait_installed);
    status_uint(&row, "helpers", ppar_helpers);
    status_text(&row, "order", ppar_order_names[ppar_order >= 0 && ppar_order < 3 ? ppar_order : 0]);
    status_u64(&row, "tick", ppar_last_tick);
    status_u64(&row, "passes", ppar_passes);
    status_u64(&row, "batches", ppar_batches);
    status_uint(&row, "agents", ppar_ntasks);
    status_uint(&row, "groups", ppar_last_groups);
    status_uint(&row, "largest", ppar_last_largest);
    status_u64(&row, "members", ppar_last_members);
    status_u64(&row, "unmapped", ppar_last_unmapped);
    status_u64(&row, "pass_us", ppar_last_pass_us);
    status_u64(&row, "job_us", ppar_last_job_us);
    status_u64(&row, "walk_us", ppar_last_walk_us);
    status_u64(&row, "splice_us", ppar_last_splice_us);
    status_u64(&row, "wait_us", ppar_last_wait_us);
    status_u64(&row, "max_pass_us", ppar_max_pass_us);
    status_uint(&row, "queued", ppar_last_helpers);
    status_u64(&row, "joined", ppar_last_joined);
    status_u64(&row, "sum_pass_us", ppar_sum_pass_us);
    status_u64(&row, "sum_job_us", ppar_sum_job_us);
    status_u64(&row, "sum_walk_us", ppar_sum_walk_us);
    status_u64(&row, "sum_splice_us", ppar_sum_splice_us);
    status_u64(&row, "sum_wait_us", ppar_sum_wait_us);
    status_i64(&row, "own_groups", ppar_own_groups);
    status_i64(&row, "helper_groups", ppar_helper_groups);
    status_i64(&row, "helper_starts", ppar_helper_starts);
    status_i64(&row, "helper_late", ppar_helper_late);
    status_i64(&row, "queue_refused", ppar_queue_refused);
    status_uint(&row, "no_token", ppar_no_token);
    status_hex64(&row, "order_hash", ppar_last_hash);
    status_u64(&row, "inline", ppar_inline_passes);
    status_u64(&row, "lists_us", ppar_last_lists_us);
    status_u64(&row, "keys_us", ppar_last_keys_us);
    status_u64(&row, "groups_us", ppar_last_groups_us);
    status_u64(&row, "sum_lists_us", ppar_sum_lists_us);
    status_u64(&row, "sum_keys_us", ppar_sum_keys_us);
    status_u64(&row, "sum_groups_us", ppar_sum_groups_us);
    status_int(&row, "restored", ppar_restored);
    status_text(&row, "stage", ppar_stage);
    status_int(&row, "lean", lean_mode);
    status_i64(&row, "hints", ppar_hints);
    status_key(&row, "hint_bad");
    status_append_i64(&row, lean_hint_bad);
    status_append_text(&row, keyed);
    status_append_text(&row, dock);
    status_i64(&row, "failures", ppar_failures + lean_hint_bad);
    return status_end(&row);
}
