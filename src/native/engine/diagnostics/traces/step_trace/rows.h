/* Step trace, part: the status and the record rows. */

/* ---- Status and rows ---- */

/* STEP_TRACE_ARMED and STEP_TRACE_STOP: the counts, and with the chain its stage and hits per site. */
static int st_status(char *out, size_t cap) {
    int n = snprintf(
            out, cap,
            "installed=%u restored=%u ids=%u ticks=%llu calls=%lld watched_calls=%lld records=%lld dropped=%lld stage=%s",
            st_installed, st_restored, st_id_count, (unsigned long long)st_ticks, (long long)st_calls,
            (long long)st_watched_calls,
            (long long)(st_records < (LONG64)ST_RECORDS ? st_records : (LONG64)ST_RECORDS),
            (long long)st_dropped, st_stage);
    if (n <= 0 || (size_t)n >= cap) {
        return 0;
    }
    if (!st_chain_wanted) {
        return n;
    }
    int m = snprintf(
            out + n, cap - (size_t)n,
            " chain=%s chain_installed=%u chain_restored=%u chain_owned=%d chain_recorded=%lld chain_no_slot=%lld chain_hits=",
            st_chain_stage, st_chain_installed, st_chain_restored, st_chain_installed ? st_chain_owned() : -1,
            (long long)st_chain_recorded, (long long)st_chain_no_slot);
    if (m <= 0 || (size_t)(n += m) >= cap) {
        return 0;
    }
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        m = snprintf(out + n, cap - (size_t)n, "%s%s:%lld", i ? "," : "", st_chain_site_name(i),
                     (long long)st_chain_hits[i]);
        if (m <= 0 || (size_t)(n += m) >= cap) {
            return 0;
        }
    }
    m = snprintf(
            out + n, cap - (size_t)n,
            " fm_kept=%lld pt_kept=%lld pt_conv=%lld pt_no_slot=%lld pt_levels=%lld sg_installed=%u sg_calls=%lld sg_kept=%lld ps_kept=%lld",
            (long long)st_fm_kept, (long long)st_pt_kept, (long long)st_pt_conversions,
            (long long)st_pt_no_slot, (long long)st_pt_levels_probed, st_sg_installed, (long long)st_sg_calls,
            (long long)st_sg_kept, (long long)st_ps_kept);
    if (m <= 0 || (size_t)(n += m) >= cap) {
        return 0;
    }
    m = snprintf(out + n, cap - (size_t)n,
                 " hw_installed=%u hw_calls=%lld hw_kept=%lld hw_banking=%lld pc_kept=%lld oc_kept=%lld",
                 st_hw_installed, (long long)st_hw_calls, (long long)st_hw_kept, (long long)st_hw_banking,
                 (long long)st_pc_kept, (long long)st_oc_kept);
    if (m <= 0 || (size_t)(n += m) >= cap) {
        return 0;
    }
    m = snprintf(out + n, cap - (size_t)n,
                 " sp_kept=%lld sp_caps=%lld sp_solver=%lld sp_gated=%lld sp_seq=%lld", (long long)st_sp_kept,
                 (long long)st_sp_caps, (long long)st_sp_solver, (long long)st_sp_gated,
                 (long long)st_sp_sequence);
    if (m <= 0 || (size_t)(n += m) >= cap) {
        return 0;
    }
    return n;
}
static int st_hex(char *out, size_t cap, const unsigned char *bytes, size_t n) {
    static const char digits[] = "0123456789abcdef";
    if (cap < n * 2 + 1) {
        return 0;
    }
    for (size_t i = 0; i < n; i++) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 15];
    }
    out[n * 2] = 0;
    return 1;
}
/* Row index = record * 25 + chunk: 0 args, 1-2 model before, 3-4 model after, 5-10 agent before, 11-16 agent
 * after, 17-20 pose before, 21-24 pose after (offset from the first bank; banks= read,written index before /
 * after); with FR8 armed 53 rows a record, 25 the chain's words, 26-29 the spline after the step (FR9), 30-35
 * the formation calls (FR17, 0x200 bytes a call), 36-59 the path point conversions (FR18/FR20, 0x800 bytes an
 * entry), 60-67 the SetTarget calls (FR19, 0x200 bytes a call), 68-75 the path sets (FR20, 0x400 bytes an
 * entry; FR21's point calls too), 76-107 the highway capture (FR21, 0x2000 bytes): 108 rows a record; FR25:
 * the path sets 12 entries (48 rows), then 64 rows of solver captures (0x4000 bytes): 212 rows a record. */
static int st_row(uint64_t index, char *out, size_t cap) {
    const uint64_t record = index / st_chunks, chunk = index % st_chunks;
    LONG64 count = InterlockedCompareExchange64(&st_records, 0, 0);
    if (!st_ring || record >= ST_RECORDS || (LONG64)record >= count) {
        return 0;
    }
    const st_record_t *r = &st_ring[record];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)record + 1) {
        return 0;
    }
    static const char *const parts[15] = {"args",     "model_pre", "model_post", "agent_pre", "agent_post",
                                          "pose_pre", "pose_post", "chain",      "spline",    "formation",
                                          "path",     "settarget", "pathset",    "hwcap",     "spcap"};
    unsigned part, offset;
    const unsigned char *bytes;
    size_t size;
    if (chunk == ST_CHUNKS) {
        part = 7;
        offset = 0;
        bytes = (const unsigned char *)r->chain;
        size = sizeof(r->chain);
    } else if (chunk > ST_CHUNKS + ST_SPLINE_CHUNKS + ST_FM_CHUNKS + ST_PT_CHUNKS + ST_SG_CHUNKS +
                               ST_PS_CHUNKS + ST_HW_CHUNKS) {
        part = 14;
        offset = (unsigned)(chunk - ST_CHUNKS - 1 - ST_SPLINE_CHUNKS - ST_FM_CHUNKS - ST_PT_CHUNKS -
                            ST_SG_CHUNKS - ST_PS_CHUNKS - ST_HW_CHUNKS) *
                 ST_CHUNK;
        bytes = (const unsigned char *)r->spcap + offset;
        size = ST_CHUNK;
    } else if (chunk >
               ST_CHUNKS + ST_SPLINE_CHUNKS + ST_FM_CHUNKS + ST_PT_CHUNKS + ST_SG_CHUNKS + ST_PS_CHUNKS) {
        part = 13;
        offset = (unsigned)(chunk - ST_CHUNKS - 1 - ST_SPLINE_CHUNKS - ST_FM_CHUNKS - ST_PT_CHUNKS -
                            ST_SG_CHUNKS - ST_PS_CHUNKS) *
                 ST_CHUNK;
        bytes = (const unsigned char *)r->hwcap + offset;
        size = ST_CHUNK;
    } else if (chunk > ST_CHUNKS + ST_SPLINE_CHUNKS + ST_FM_CHUNKS + ST_PT_CHUNKS + ST_SG_CHUNKS) {
        part = 12;
        offset = (unsigned)(chunk - ST_CHUNKS - 1 - ST_SPLINE_CHUNKS - ST_FM_CHUNKS - ST_PT_CHUNKS -
                            ST_SG_CHUNKS) *
                 ST_CHUNK;
        bytes = (const unsigned char *)r->pathset + offset;
        size = ST_CHUNK;
    } else if (chunk > ST_CHUNKS + ST_SPLINE_CHUNKS + ST_FM_CHUNKS + ST_PT_CHUNKS) {
        part = 11;
        offset =
                (unsigned)(chunk - ST_CHUNKS - 1 - ST_SPLINE_CHUNKS - ST_FM_CHUNKS - ST_PT_CHUNKS) * ST_CHUNK;
        bytes = (const unsigned char *)r->settarget + offset;
        size = ST_CHUNK;
    } else if (chunk > ST_CHUNKS + ST_SPLINE_CHUNKS + ST_FM_CHUNKS) {
        part = 10;
        offset = (unsigned)(chunk - ST_CHUNKS - 1 - ST_SPLINE_CHUNKS - ST_FM_CHUNKS) * ST_CHUNK;
        bytes = (const unsigned char *)r->path + offset;
        size = ST_CHUNK;
    } else if (chunk > ST_CHUNKS + ST_SPLINE_CHUNKS) {
        part = 9;
        offset = (unsigned)(chunk - ST_CHUNKS - 1 - ST_SPLINE_CHUNKS) * ST_CHUNK;
        bytes = (const unsigned char *)r->formation + offset;
        size = ST_CHUNK;
    } else if (chunk > ST_CHUNKS) {
        part = 8;
        offset = (unsigned)(chunk - ST_CHUNKS - 1) * ST_CHUNK;
        bytes = r->spline + offset;
        size = ST_SPLINE_BYTES - offset < ST_CHUNK ? ST_SPLINE_BYTES - offset : ST_CHUNK;
    } else if (chunk == 0) {
        part = 0;
        offset = 0;
        bytes = r->vector;
        size = 16;
    } else if (chunk < 5) {
        part = chunk < 3 ? 1 : 2;
        offset = (unsigned)((chunk - 1) % 2) * ST_CHUNK;
        bytes = (part == 1 ? r->model_pre : r->model_post) + offset;
        size = ST_CHUNK;
    } else if (chunk < 17) {
        part = chunk < 11 ? 3 : 4;
        offset = (unsigned)((chunk - 5) % 6) * ST_CHUNK;
        bytes = (part == 3 ? r->agent_pre : r->agent_post) + offset;
        size = ST_AGENT_BYTES - offset < ST_CHUNK ? ST_AGENT_BYTES - offset : ST_CHUNK;
    } else {
        part = chunk < 21 ? 5 : 6;
        offset = (unsigned)((chunk - 17) % 4) * ST_CHUNK;
        bytes = (part == 5 ? r->pose_pre : r->pose_post) + offset;
        size = ST_POSE_BYTES - offset < ST_CHUNK ? ST_POSE_BYTES - offset : ST_CHUNK;
    }
    char hex[ST_CHUNK * 2 + 1];
    if (!st_hex(hex, sizeof(hex), bytes, size)) {
        return 0;
    }
    uint32_t dt_bits;
    uint64_t time_bits;
    memcpy(&dt_bits, &r->dt, 4);
    memcpy(&time_bits, &r->time, 8);
    int n = snprintf(
            out, cap,
            "index=%llu tick=%llu key=%016llx ordinal=%u thread=%s part=%s offset=%x dt=%08x time=%016llx bytes=%s banks=%x,%x/%x,%x",
            (unsigned long long)index, (unsigned long long)r->tick, (unsigned long long)r->key, r->ordinal,
            r->thread ? "other" : "ui", parts[part], offset, dt_bits, (unsigned long long)time_bits, hex,
            r->banks_pre[0], r->banks_pre[1], r->banks_post[0], r->banks_post[1]);
    return n > 0 && (size_t)n < cap ? n : 0;
}
