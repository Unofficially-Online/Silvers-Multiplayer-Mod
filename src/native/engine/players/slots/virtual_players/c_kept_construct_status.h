/* Virtual players, kept C part (C in both builds; the Rust build includes it after its shell): the
 * 'construct' spike's part of the status row. */

static int vps_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            " spike=construct spike_stage=%s why=%s at=%llu due=%llu p1_refs=%d p2_refs=%d singleton=%d rng=%d render=%d "
            "context=%d guard=%llu checks=%llu",
            vps_stage, vps_why, (unsigned long long)vps_at, (unsigned long long)vps_tick, vps_p1_refs,
            vps_p2_refs, vps_singleton_moved, vps_rng_moved, vps_render_moved, vps_context_moved,
            (unsigned long long)vps_guard_bytes, (unsigned long long)vps_checks);
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    for (unsigned i = 0; i < vps_guard_listed; i++) {
        int more = snprintf(out + n, capacity - (size_t)n, "%s%x", i ? "," : " guard_at=", vps_guard_rva[i]);
        if (more < 0 || (size_t)(n + more) >= capacity) {
            return 0;
        }
        n += more;
    }
    return n;
}
