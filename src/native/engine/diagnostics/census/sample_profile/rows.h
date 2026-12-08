/* Sample profile, part: the status row and the rows (SAMPLE_PROFILE_ROW): the marks, then the largest inner
 * entries, the gate's functions and the gate's callers. Tools parse them by their keys. */

static int sprof_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            "armed=%d period_ms=%u modules=%u samples=%llu step=%llu walked=%llu leaf=%llu/%llu/%llu/%llu "
            "truncated=%llu unwalked=%llu faults=%llu failed=%llu dropped=%llu frames=%llu pause_us=%llu pause_max_us=%llu retargets=%llu stage=%s",
            sprof_armed, sprof_period_ms, sprof_module_count, (unsigned long long)sprof_samples,
            (unsigned long long)sprof_step, (unsigned long long)sprof_walked,
            (unsigned long long)sprof_leaf_x4, (unsigned long long)sprof_leaf_gate,
            (unsigned long long)sprof_leaf_other, (unsigned long long)sprof_leaf_unknown,
            (unsigned long long)sprof_truncated, (unsigned long long)sprof_unwalked,
            (unsigned long long)sprof_faults, (unsigned long long)sprof_failed,
            (unsigned long long)sprof_dropped, (unsigned long long)sprof_frames,
            (unsigned long long)sprof_pause_us, (unsigned long long)sprof_pause_max_us,
            (unsigned long long)sprof_retargets, sprof_stage);
    return n > 0 && (size_t)n < capacity ? n : 0;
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
    int n = 0;
    if (index < SPROF_MARKS) {
        const sprof_mark *m = &sprof_marks[index];
        n = snprintf(out, capacity, "index=%u kind=mark label=%s rva=%x count=%llu step=%llu", index,
                     m->label, m->rva, (unsigned long long)m->count, (unsigned long long)m->step);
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
                n = snprintf(out, capacity, "index=%u kind=gatecaller rva=%x leaf=%x count=%llu step=%llu",
                             index, key & 0xffffffu, sprof_leaves[key >> 24],
                             (unsigned long long)sprof_gate_caller_top[k].count,
                             (unsigned long long)sprof_gate_caller_top[k].step);
                return n > 0 && (size_t)n < capacity ? n : 0;
            }
            n = snprintf(out, capacity, "index=%u kind=gate rva=%x calls=%d count=%llu step=%llu", index,
                         sprof_gate_top[k].key & ~SPROF_GATE_CALLS,
                         (sprof_gate_top[k].key & SPROF_GATE_CALLS) != 0,
                         (unsigned long long)sprof_gate_top[k].count,
                         (unsigned long long)sprof_gate_top[k].step);
            return n > 0 && (size_t)n < capacity ? n : 0;
        }
        n = snprintf(out, capacity, "index=%u kind=inner rva=%x site=%d count=%llu step=%llu", index,
                     sprof_top[k].key & ~SPROF_SITE, (sprof_top[k].key & SPROF_SITE) != 0,
                     (unsigned long long)sprof_top[k].count, (unsigned long long)sprof_top[k].step);
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
