/* Step trace, part: the status and the record rows. */

/* ---- Status and rows ---- */

/* st_status's chain fields: the chain hook, its hits per site, then what each stage kept. */
static void st_status_chain(status_row *row) {
    status_text(row, "chain", st_chain_stage);
    status_uint(row, "chain_installed", st_chain_installed);
    status_uint(row, "chain_restored", st_chain_restored);
    status_int(row, "chain_owned", st_chain_installed ? st_chain_owned() : -1);
    status_i64(row, "chain_recorded", st_chain_recorded);
    status_i64(row, "chain_no_slot", st_chain_no_slot);
    status_key(row, "chain_hits");
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        status_append_text(row, i ? "," : "");
        status_append_text(row, st_chain_site_name(i));
        status_append_text(row, ":");
        status_append_i64(row, st_chain_hits[i]);
    }
    status_i64(row, "fm_kept", st_fm_kept);
    status_i64(row, "pt_kept", st_pt_kept);
    status_i64(row, "pt_conv", st_pt_conversions);
    status_i64(row, "pt_no_slot", st_pt_no_slot);
    status_i64(row, "pt_levels", st_pt_levels_probed);
    status_uint(row, "sg_installed", st_sg_installed);
    status_i64(row, "sg_calls", st_sg_calls);
    status_i64(row, "sg_kept", st_sg_kept);
    status_i64(row, "ps_kept", st_ps_kept);
    status_uint(row, "hw_installed", st_hw_installed);
    status_i64(row, "hw_calls", st_hw_calls);
    status_i64(row, "hw_kept", st_hw_kept);
    status_i64(row, "hw_banking", st_hw_banking);
    status_i64(row, "pc_kept", st_pc_kept);
    status_i64(row, "oc_kept", st_oc_kept);
    status_i64(row, "sp_kept", st_sp_kept);
    status_i64(row, "sp_caps", st_sp_caps);
    status_i64(row, "sp_solver", st_sp_solver);
    status_i64(row, "sp_gated", st_sp_gated);
    status_i64(row, "sp_seq", st_sp_sequence);
}
/* STEP_TRACE_ARMED and STEP_TRACE_STOP: the counts, and with the chain its stage and hits per site. */
static int st_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_uint(&row, "installed", st_installed);
    status_uint(&row, "restored", st_restored);
    status_uint(&row, "ids", st_id_count);
    status_u64(&row, "ticks", st_ticks);
    status_i64(&row, "calls", st_calls);
    status_i64(&row, "watched_calls", st_watched_calls);
    status_i64(&row, "records", st_records < (LONG64)ST_RECORDS ? st_records : (LONG64)ST_RECORDS);
    status_i64(&row, "dropped", st_dropped);
    status_text(&row, "stage", st_stage);
    if (st_chain_wanted && status_fits(&row)) {
        st_status_chain(&row);
    }
    return status_end(&row);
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
    status_row row = status_begin(out, cap);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "key", r->key);
    status_uint(&row, "ordinal", r->ordinal);
    status_text(&row, "thread", r->thread ? "other" : "ui");
    status_text(&row, "part", parts[part]);
    status_hex(&row, "offset", offset);
    status_hex_digits(&row, "dt", dt_bits, 8);
    status_hex64(&row, "time", time_bits);
    status_text(&row, "bytes", hex);
    status_key(&row, "banks");
    status_append_hex(&row, r->banks_pre[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r->banks_pre[1]);
    status_append_text(&row, "/");
    status_append_hex(&row, r->banks_post[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r->banks_post[1]);
    return status_end(&row);
}
