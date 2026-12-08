/* Sample profile, part: the status row and the rows (SAMPLE_PROFILE_ROW): the marks, then the largest inner
 * entries, the gate's functions and the gate's callers. Tools parse them by their keys. */

static int sprof_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", sprof_armed);
    status_uint(&row, "period_ms", sprof_period_ms);
    status_uint(&row, "modules", sprof_module_count);
    status_u64(&row, "samples", sprof_samples);
    status_u64(&row, "step", sprof_step);
    status_u64(&row, "walked", sprof_walked);
    status_key(&row, "leaf");
    status_append_u64(&row, sprof_leaf_x4);
    status_append_text(&row, "/");
    status_append_u64(&row, sprof_leaf_gate);
    status_append_text(&row, "/");
    status_append_u64(&row, sprof_leaf_other);
    status_append_text(&row, "/");
    status_append_u64(&row, sprof_leaf_unknown);
    status_u64(&row, "truncated", sprof_truncated);
    status_u64(&row, "unwalked", sprof_unwalked);
    status_u64(&row, "faults", sprof_faults);
    status_u64(&row, "failed", sprof_failed);
    status_u64(&row, "dropped", sprof_dropped);
    status_u64(&row, "frames", sprof_frames);
    status_u64(&row, "pause_us", sprof_pause_us);
    status_u64(&row, "pause_max_us", sprof_pause_max_us);
    status_u64(&row, "retargets", sprof_retargets);
    status_text(&row, "stage", sprof_stage);
    return status_end(&row);
}
/* Largest count first, then by key. */
static int sprof_top_order(const void *a, const void *b) {
    const sprof_count *x = a, *y = b;
    if (x->count != y->count) {
        return x->count > y->count ? -1 : 1;
    }
    return x->key < y->key ? -1 : x->key > y->key;
}
/* The SPROF_TOP largest entries of a table, largest first. */
static unsigned sprof_top_of(const sprof_count *table, unsigned size, sprof_count *top) {
    unsigned count = 0;
    for (unsigned i = 0; i < size; i++) {
        if (!table[i].count) {
            continue;
        }
        if (count < SPROF_TOP) {
            top[count++] = table[i];
            continue;
        }
        unsigned low = 0;
        for (unsigned j = 1; j < SPROF_TOP; j++) {
            if (sprof_top_order(&top[j], &top[low]) > 0) {
                low = j;
            }
        }
        if (sprof_top_order(&table[i], &top[low]) < 0) {
            top[low] = table[i];
        }
    }
    qsort(top, count, sizeof(*top), sprof_top_order);
    return count;
}
/* Rows: 0..SPROF_MARKS-1 the marks, then the largest inner entries, the largest gate functions and the gate
 * callers. The lists are taken when row SPROF_MARKS is asked for. 0 past the end. */
static int sprof_row(unsigned index, char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    if (index < SPROF_MARKS) {
        const sprof_mark *m = &sprof_marks[index];
        status_uint(&row, "index", index);
        status_text(&row, "kind", "mark");
        status_text(&row, "label", m->label);
        status_hex(&row, "rva", m->rva);
        status_u64(&row, "count", m->count);
        status_u64(&row, "step", m->step);
    } else {
        unsigned k = index - (unsigned)SPROF_MARKS;
        if (!k) {
            sprof_top_count = sprof_top_of(sprof_inner, SPROF_INNER, sprof_top);
            sprof_gate_top_count = sprof_top_of(sprof_gate, SPROF_GATE, sprof_gate_top);
            sprof_gate_caller_top_count = sprof_top_of(sprof_gate_caller, SPROF_GATE, sprof_gate_caller_top);
        }
        if (k >= sprof_top_count) { /* then the gate's functions */
            k -= sprof_top_count;
            if (k >= sprof_gate_top_count) { /* then the gate leaves' callers */
                k -= sprof_gate_top_count;
                if (k >= sprof_gate_caller_top_count) {
                    return 0;
                }
                const uint32_t key = sprof_gate_caller_top[k].key;
                status_uint(&row, "index", index);
                status_text(&row, "kind", "gatecaller");
                status_hex(&row, "rva", key & 0xffffffu);
                status_hex(&row, "leaf", sprof_leaves[key >> 24]);
                status_u64(&row, "count", sprof_gate_caller_top[k].count);
                status_u64(&row, "step", sprof_gate_caller_top[k].step);
                return status_end(&row);
            }
            status_uint(&row, "index", index);
            status_text(&row, "kind", "gate");
            status_hex(&row, "rva", sprof_gate_top[k].key & ~SPROF_GATE_CALLS);
            status_int(&row, "calls", (sprof_gate_top[k].key & SPROF_GATE_CALLS) != 0);
            status_u64(&row, "count", sprof_gate_top[k].count);
            status_u64(&row, "step", sprof_gate_top[k].step);
            return status_end(&row);
        }
        status_uint(&row, "index", index);
        status_text(&row, "kind", "inner");
        status_hex(&row, "rva", sprof_top[k].key & ~SPROF_SITE);
        status_int(&row, "site", (sprof_top[k].key & SPROF_SITE) != 0);
        status_u64(&row, "count", sprof_top[k].count);
        status_u64(&row, "step", sprof_top[k].step);
    }
    return status_end(&row);
}
