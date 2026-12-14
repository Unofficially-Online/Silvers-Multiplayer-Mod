/* Nav meshes, part: the 'agreed' release. */

/* ---- The 'agreed' release ---- */

/* This client's 'navmesh' section: 8 hex (u32 little endian, the take it built); 0 while no build waits for
 * agreement or this client's is not done. Local (the proposal). */
static int nmesh_report_text(char *out, size_t cap) {
    if (!nmesh_agreed || nmesh_mode != NMESH_ASYNC || !nmesh_installed || !nmesh_lock_ready ||
        cap < 2 * NMESH_AGREE_BYTES + 1) {
        return 0;
    }
    EnterCriticalSection(&nmesh_lock);
    const uint64_t waiting = nmesh_ag_take, ready = nmesh_ready_take;
    LeaveCriticalSection(&nmesh_lock);
    if (!waiting || ready < waiting || ready > 0xffffffffull) {
        return 0;
    }
    for (unsigned i = 0; i < NMESH_AGREE_BYTES; i++) {
        snprintf(out + 2 * i, 3, "%02x", (unsigned)((ready >> (8 * i)) & 0xffu));
    }
    ++nmesh_agree_reports;
    return 2 * NMESH_AGREE_BYTES;
}
/* Two lowercase hex digits. */
static int nmesh_hex_byte(const char *h, unsigned *v) {
    unsigned x = 0;
    for (unsigned i = 0; i < 2; i++) {
        char c = h[i];
        unsigned d = c >= '0' && c <= '9'   ? (unsigned)(c - '0')
                     : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10)
                                            : 16;
        if (d > 15) {
            return 0;
        }
        x = x << 4 | d;
    }
    *v = x;
    return 1;
}
/* Admission of tick A, every client with the identical blobs. payloads: the slots' 'navmesh' sections, comma
 * separated ('' for none); silent: bit k-1 for a slot whose blob is not its own client's. The build waiting
 * for agreement is released at the join of A when every other slot covers it. The receipt (NMA_1), 0 refused.
 * MoveWorker. */
static int nmesh_agree_text(uint64_t tick, unsigned clients, const char *payloads, unsigned silent, char *out,
                            size_t cap) {
    if (!nmesh_agreed || nmesh_mode != NMESH_ASYNC || !nmesh_installed || !nmesh_lock_ready || !payloads ||
        clients < 1 || clients > GATE_CLIENTS_MAX) {
        return 0;
    }
    const unsigned all = (1u << clients) - 1u;
    silent &= all;
    uint64_t parsed[GATE_CLIENTS_MAX];
    int has[GATE_CLIENTS_MAX];
    memset(has, 0, sizeof(has));
    const char *at = payloads;
    for (unsigned k = 0; k < clients; k++) {
        size_t n = strcspn(at, ",");
        if (n == 2 * NMESH_AGREE_BYTES) {
            uint64_t v = 0;
            for (unsigned i = 0; i < NMESH_AGREE_BYTES; i++) {
                unsigned b;
                if (!nmesh_hex_byte(at + 2 * i, &b)) {
                    return 0;
                }
                v |= (uint64_t)b << (8 * i);
            }
            parsed[k] = v;
            has[k] = 1;
        } else if (n) {
            return 0;
        }
        at += n;
        if (k + 1 < clients) {
            if (*at != ',') {
                return 0;
            }
            ++at;
        }
    }
    if (*at) {
        return 0;
    }
    EnterCriticalSection(&nmesh_lock);
    ++nmesh_agree_admissions;
    for (unsigned k = 0; k < clients; k++) {
        if (has[k] && (!nmesh_slot_seen[k] || parsed[k] > nmesh_slot_ready[k])) {
            nmesh_slot_ready[k] = parsed[k];
            nmesh_slot_seen[k] = 1;
        }
    }
    nmesh_agree_silent = silent;
    if (nmesh_ag_take && silent != all) { /* nobody plays: nothing to agree on (the cap releases it) */
        int every = 1;
        for (unsigned k = 0; k < clients && every; k++) {
            every = (silent >> k & 1u) || (nmesh_slot_seen[k] && nmesh_slot_ready[k] >= nmesh_ag_take);
        }
        if (every) {
            const uint64_t release = tick > nmesh_ag_take ? tick : nmesh_ag_take + 1u;
            if (nmesh_b.active && nmesh_b.async && nmesh_b.snapped && nmesh_b.take == nmesh_ag_take &&
                release < nmesh_b.release) {
                nmesh_b.release = release;
                nmesh_b.k = release - nmesh_b.take;
            }
            const uint64_t wait = release - nmesh_ag_take;
            ++nmesh_agreements;
            nmesh_agree_wait += wait;
            if (wait > nmesh_agree_max_wait) {
                nmesh_agree_max_wait = wait;
            }
            if (silent) {
                ++nmesh_agree_unheard;
            }
            nmesh_ag_take = 0;
        }
    }
    LeaveCriticalSection(&nmesh_lock);
    int n = snprintf(out, cap, "NMA_1");
    return n > 0 && (size_t)n < cap ? n : 0;
}
