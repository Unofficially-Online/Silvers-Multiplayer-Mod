/* Warp RNG, part: rows and status. */

/* ---- Rows and status ---- */

static void wr_hex(char *out, const unsigned char *bytes, unsigned n) {
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < n; i++) {
        out[2 * i] = digits[bytes[i] >> 4];
        out[2 * i + 1] = digits[bytes[i] & 15];
    }
    out[2 * n] = 0;
}

static int wr_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&wr_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)WR_RING && index < (uint64_t)(count - (LONG64)WR_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const wr_row_t *r = &wr_ring[index % WR_RING];
    if (r->kind == WR_ROW_WATCH) {
        const wr_watch_t *m = &wr_watch_ring[r->watch % WR_WATCH_RING];
        char t[0x81], rec[0x81], pt[0x21], fr[2 * WR_FRAME_BYTES + 1];
        if (m->has_transform) {
            wr_hex(t, m->transform, 0x40);
        } else {
            strcpy(t, "-");
        }
        if (m->has_record) {
            wr_hex(rec, m->record, 0x40);
        } else {
            strcpy(rec, "-");
        }
        if (m->has_pointed) {
            wr_hex(pt, m->pointed, 16);
        } else {
            strcpy(pt, "-");
        }
        if (m->has_frame) {
            wr_hex(fr, m->frame, WR_FRAME_BYTES);
        } else {
            strcpy(fr, "-");
        }
        char own[0x81], up[0x81], rel[2 * 16 * WR_RELS + 1];
        if (m->has_own) {
            wr_hex(own, m->own, 0x40);
        } else {
            strcpy(own, "-");
        }
        if (m->has_up) {
            wr_hex(up, m->up, 0x40);
        } else {
            strcpy(up, "-");
        }
        if (m->rel_mask) {
            wr_hex(rel, &m->rel[0][0], 16 * WR_RELS);
        } else {
            strcpy(rel, "-");
        }
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_text(&row, "kind", "watch");
        status_key(&row, "key");
        status_append_char(&row, r->klass == WORLD_KEY_CREATED ? 'c'
                                 : r->klass == WORLD_KEY_SAVED ? 's'
                                                               : '-');
        status_append_text(&row, ":");
        status_append_hex64(&row, r->key);
        status_uint(&row, "ordinal", r->ordinal);
        status_hex64(&row, "space", r->space);
        status_hex64(&row, "zone", r->zone);
        status_text(&row, "transform", t);
        status_text(&row, "record", rec);
        status_text(&row, "pointed", pt);
        status_text(&row, "frame", fr);
        status_text(&row, "own", own);
        status_text(&row, "up", up);
        status_hex64(&row, "parent", m->parent);
        status_hex64(&row, "grand", m->grand);
        status_text(&row, "rel", rel);
        status_hex(&row, "mask", m->rel_mask);
        status_key(&row, "ids");
        status_append_hex64(&row, m->ids[0]);
        status_append_text(&row, ",");
        status_append_hex64(&row, m->ids[1]);
        status_append_text(&row, ",");
        status_append_hex64(&row, m->ids[2]);
        status_append_text(&row, ",");
        status_append_hex64(&row, m->ids[3]);
        status_append_text(&row, ",");
        status_append_hex64(&row, m->ids[4]);
        status_append_text(&row, ",");
        status_append_hex64(&row, m->ids[5]);
        return status_end(&row);
    }
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_key(&row, "key");
    status_append_char(&row, r->klass == WORLD_KEY_CREATED ? 'c' : r->klass == WORLD_KEY_SAVED ? 's' : '-');
    status_append_text(&row, ":");
    status_append_hex64(&row, r->key);
    status_uint(&row, "ordinal", r->ordinal);
    status_hex64(&row, "space", r->space);
    status_uint(&row, "flag", r->flag);
    status_uint(&row, "direction", r->direction);
    status_uint(&row, "keyed", r->keyed);
    status_hex64(&row, "natural", r->natural);
    status_hex64(&row, "word", r->word);
    status_uint(&row, "draws", r->draws);
    status_hex64(&row, "time", r->time);
    status_hex64(&row, "now", r->now);
    status_hex(&row, "site", r->site);
    status_text(&row, "thread", path_thread_name(r->thread));
    status_u64(&row, "posted", r->posted);
    status_hex64(&row, "zone", r->zone);
    return status_end(&row);
}

static int wr_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", wr_mode == WR_SPLIT ? "split" : wr_mode == WR_OBSERVE ? "observe" : "off");
    status_int(&row, "installed", wr_installed);
    status_i64(&row, "calls", wr_calls);
    status_u64(&row, "admitted", wr_admitted);
    status_u64(&row, "keyed", wr_keyed);
    status_u64(&row, "unmapped", wr_unmapped);
    status_u64(&row, "foreign", wr_foreign);
    status_u64(&row, "outside", wr_outside);
    status_u64(&row, "full", wr_full);
    status_u64(&row, "drew", wr_drew);
    status_u64(&row, "draws", wr_draws);
    status_u64(&row, "unknown", wr_unknown);
    status_i64(&row, "constructed", wr_constructed);
    status_u64(&row, "attributed", wr_attributed);
    status_i64(&row, "rows", wr_rows);
    status_int(&row, "restored", wr_restored);
    status_text(&row, "stage", wr_stage);
    status_i64(&row, "failures", wr_failures);
    status_i64(&row, "watches", wr_watches);
    status_i64(&row, "framed", wr_framed);
    status_int(&row, "frame_pin", wr_frame_ok);
    return status_end(&row);
}
