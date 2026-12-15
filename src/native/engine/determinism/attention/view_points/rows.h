/* View points, part: diagnostic rows (native_gate_view_rows, off by default).
 * One row each time an object's evaluated level changes: the tick, its portable key, its class, which
 * slot-703 implementation ran (its vtable) and who asked (the return addresses above SetAttention). Use it to
 * find the objects whose level still differs between two PCs: compare the two clients' rows.
 * Also a table of every evaluation's caller, so a PC that runs one evaluation more shows where it came from.
 * Rows start with the first admitted step; loading evaluations are not recorded. */

/* ---- The row ring ---- */

static int view_rows_armed; /* shared: tests read it */
static struct view_points_rows view_points_rows;

/* ---- Who asked ---- */

/* The trigger: the first image return address above SetAttention's body. With chain, also the
 * next `depth` image return addresses above it, which say who asked the trigger. 0xffffffff when absent. */
static uint32_t view_row_trigger_depth(uint32_t *chain, unsigned depth) {
    void *frames[24 + VIEW_ROW_CHAIN];
    USHORT n = unwind_capture(1, 24 + VIEW_ROW_CHAIN, frames, NULL);
    uint32_t trigger = 0xffffffffu;
    unsigned k = 0;
    if (chain) {
        for (unsigned i = 0; i < depth; i++) {
            chain[i] = 0xffffffffu;
        }
    }
    for (USHORT i = 0; i < n; i++) {
        const x4_u32 code = x4_code_rva(frames[i]);
        if (!code.ok) {
            continue;
        }
        const uint32_t rva = code.value;
        if (rva >= X4_RVA_COMPONENT_SET_ATTENTION && rva < X4_RVA_COMPONENT_SET_ATTENTION_END) {
            continue;
        }
        if (trigger == 0xffffffffu) {
            trigger = rva;
            if (!chain) {
                break;
            }
            continue;
        }
        if (k < depth) {
            chain[k++] = rva;
        } else {
            break;
        }
    }
    return trigger;
}
static uint32_t view_row_trigger_chain(uint32_t *chain) {
    return view_row_trigger_depth(chain, 4);
}
static uint32_t view_row_trigger(void) {
    return view_row_trigger_chain(NULL);
}

/* ---- Rows ---- */

/* A row when the object's level (and in 'observe' its camera level) differs from its last evaluation. */
static void view_row_note(x4_component object, int level, int camera) {
    if (boot_mode && boot_phase != 3) {
        return; /* loading evaluations are not compared */
    }
    if (!view_points_rows.started) {
        memset(view_points_rows.seen, 0, sizeof(view_points_rows.seen));
        view_points_rows.started = 1;
    }
    unsigned h =
            (unsigned)((x4_component_identity(object) * 0x9e3779b97f4a7c15ULL) >> 46) & (VIEW_ROW_SEEN - 1);
    unsigned n = 0;
    for (; n < VIEW_ROW_PROBES; n++, h = (h + 1) & (VIEW_ROW_SEEN - 1)) {
        if (x4_is_null(view_points_rows.seen[h].object) || x4_same(view_points_rows.seen[h].object, object)) {
            break;
        }
    }
    if (n == VIEW_ROW_PROBES) {
        ++view_points_rows.full;
        return;
    }
    if (x4_same(view_points_rows.seen[h].object, object) && view_points_rows.seen[h].level == level &&
        view_points_rows.seen[h].camera == camera) {
        return;
    }
    view_points_rows.seen[h].object = object;
    view_points_rows.seen[h].level = level;
    view_points_rows.seen[h].camera = camera;
    view_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.level = level;
    r.camera = camera;
    r.vtable = 0xffffffffu;
    r.trigger = view_row_trigger_depth(r.chain, VIEW_ROW_CHAIN);
    unsigned klass = WORLD_KEY_NONE;
    const x4_u32 vtable = x4_component_vtable_rva(object);
    if (vtable.ok) {
        r.vtable = vtable.value;
    }
    const x4_u64 runtime = x4_component_runtime_id(object);
    if (runtime.ok && runtime.value) {
        r.key = world_identity_key(runtime.value, &klass);
    }
    r.klass = (unsigned char)klass;
    LONG64 index = InterlockedIncrement64(&view_points_rows.count) - 1;
    view_points_rows.ring[(uint64_t)index % VIEW_ROW_RING] = r;
}
/* Row `index` as text (gate.view_points_row); 0 when there is none yet. */
static int view_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&view_points_rows.count, 0, 0);
    int n;
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)VIEW_ROW_RING && index < (uint64_t)(count - (LONG64)VIEW_ROW_RING)) {
        return (n = snprintf(out, cap, "index=%llu evicted=1", (unsigned long long)index)) > 0 &&
                               (size_t)n < cap
                       ? n
                       : 0;
    }
    const view_row_t *r = &view_points_rows.ring[index % VIEW_ROW_RING];
    n = snprintf(
            out, cap,
            "index=%llu tick=%llu key=%016llx klass=%u vtable=%08x level=%d camera=%d trigger=%08x chain=%08x,%08x,%08x,%08x",
            (unsigned long long)index, (unsigned long long)r->tick, (unsigned long long)r->key,
            (unsigned)r->klass, r->vtable, r->level, r->camera, r->trigger, r->chain[0], r->chain[1],
            r->chain[2], r->chain[3]);
    for (unsigned i = 4; i < VIEW_ROW_CHAIN && n > 0 && (size_t)n < cap; i++) {
        n += snprintf(out + n, cap - (size_t)n, ",%08x", r->chain[i]);
    }
    return n > 0 && (size_t)n < cap ? n : 0;
}

/* ---- The callers table ---- */

/* Every admitted evaluation counted by its trigger and the trigger's own caller, kept sorted. At most
 * VIEW_CALLERS pairs; later new pairs only count as callers_other.
 * Status: callers=trigger/caller:count,... */
static void view_caller_add(uint32_t trigger, uint32_t caller) {
    unsigned i = 0;
    while (i < view_points_rows.caller_count && (view_points_rows.callers[i].trigger < trigger ||
                                                 (view_points_rows.callers[i].trigger == trigger &&
                                                  view_points_rows.callers[i].caller < caller))) {
        ++i;
    }
    if (i < view_points_rows.caller_count && view_points_rows.callers[i].trigger == trigger &&
        view_points_rows.callers[i].caller == caller) {
        ++view_points_rows.callers[i].count;
        return;
    }
    if (view_points_rows.caller_count == VIEW_CALLERS) {
        ++view_points_rows.caller_other;
        return;
    }
    memmove(view_points_rows.callers + i + 1, view_points_rows.callers + i,
            (view_points_rows.caller_count - i) * sizeof(*view_points_rows.callers));
    view_points_rows.callers[i].trigger = trigger;
    view_points_rows.callers[i].caller = caller;
    view_points_rows.callers[i].count = 1;
    ++view_points_rows.caller_count;
}
static void view_caller_note(void) {
    if (boot_mode && boot_phase != 3) {
        return; /* loading evaluations are not compared */
    }
    uint32_t chain[4];
    const uint32_t trigger = view_row_trigger_chain(chain);
    view_caller_add(trigger, chain[0]);
}
/* The table as text, at least "-"; it stops before a pair that would not fit. */
static void view_callers_text(char *out, size_t cap) {
    size_t k = 0;
    out[0] = '-';
    out[1] = 0;
    for (unsigned i = 0; i < view_points_rows.caller_count; i++) {
        char item[48];
        int n = snprintf(item, sizeof(item), "%s%x/%x:%llu", k ? "," : "",
                         view_points_rows.callers[i].trigger, view_points_rows.callers[i].caller,
                         (unsigned long long)view_points_rows.callers[i].count);
        if (n <= 0 || k + (size_t)n + 1 > cap) {
            break;
        }
        memcpy(out + k, item, (size_t)n + 1);
        k += (size_t)n;
    }
}

/* ---- Arming ---- */

/* gate.view_points_rows(): after view_arm, on the frame thread. */
static int view_rows_arm(void) {
    if (!view_installed || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!view_rows_armed) {
        memset(view_points_rows.seen, 0, sizeof(view_points_rows.seen));
        view_points_rows.count = 0;
        view_points_rows.full = 0;
        view_points_rows.started = 0;
        view_points_rows.caller_count = 0;
        view_points_rows.caller_other = 0;
        view_rows_armed = 1;
    }
    return 1;
}
