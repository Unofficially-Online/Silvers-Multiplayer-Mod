/* Join world part: the BAYS, BUILDP and SHIPCODE rows and the join watch's step probe (diagnostic). Included
 * by session/join/join_world.h only. */

/* ---- BAYS (diagnostic) ---- */

/* JOIN_BAYS (with native_gate_join_watch): every DockingBay of an ID table whose undock state is not the idle
 * one, at the saver's capture (side s) and the joiner's admission (side j): its state, the undock grant flag
 * the save has no field for, the two words the suitable-dock filter reads, and the parent's runtime ID. Read
 * only. */
#define JOIN_BAYS_VT 0x2ad9ca0u
static void join_bays_dump(const join_tables *ids, char side, uint64_t tick) {
    if (!join_watch.n || !ids) {
        return;
    }
    const size_t cap = 1u << 18;
    char *out = malloc(cap);
    size_t at = 0;
    unsigned rows = 0, bays = 0;
    if (!out) {
        return;
    }
    for (uint32_t i = 0; i < ids->nids; i++) {
        unsigned char *o = ids->ids[i].portable ? join_object(ids->ids[i].runtime) : NULL, *parent = NULL;
        uintptr_t vt = 0;
        uint32_t state = 0;
        unsigned char flag = 0, off = 0;
        double until = 0;
        uint64_t pid = 0;
        if (!o || !join_read(o, &vt, 8) || vt != (uintptr_t)X4P(JOIN_BAYS_VT)) {
            continue;
        }
        ++bays;
        if (!join_read(o + 0x368, &state, 4) || !join_read(o + 0x36c, &flag, 1) ||
            !join_read(o + 0x2c5, &off, 1) || !join_read(o + 0x370, &until, 8)) {
            continue;
        }
        if (state == 1u && !flag && !off && until == 0.0) {
            continue;
        }
        if (join_read(o + 0x70, &parent, 8) && parent) {
            (void)join_read(parent + 8, &pid, 8);
        }
        if (at + 160u >= cap) {
            crash_note_write(out, (int)at);
            at = 0;
        }
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_BAYS side=%c tick=%llu id=%016llx state=%u flag=%u off=%u until=%.6f parent=%llx\r\n",
                side, (unsigned long long)tick, (unsigned long long)ids->ids[i].portable, state, flag, off,
                until, (unsigned long long)pid);
        ++rows;
    }
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_BAYS_SUM side=%c tick=%llu bays=%u rows=%u\r\n", side,
                           (unsigned long long)tick, bays, rows);
    crash_note_write(out, (int)at);
    free(out);
}

/* ---- The watch's sides and span ---- */

/* The saver: the watched objects' runtime IDs from its ID table, then the rows of T. */
static void join_watch_session(const join_tables *t, uint64_t tick) {
    join_bays_dump(t, 's', tick); /* diagnostic */
    if (!join_watch.n) {
        return;
    }
    for (unsigned i = 0; i < join_watch.n; i++) {
        join_watch.runtime[i] = 0;
        for (uint32_t k = 0; k < t->nids; k++) {
            if (t->ids[k].portable == join_watch.portable[i]) {
                join_watch.runtime[i] = t->ids[k].runtime;
                break;
            }
        }
    }
    join_watch_dump('s', tick);
}
/* Both sides, at the boundaries after T+1 (t), T+2 (u) and, up to native_gate_join_watch_span, after each
 * later step (v). */
#define JOIN_WATCH_SPAN_MAX 600u
static uint32_t join_watch_span = 2u;

/* ---- BUILDP (diagnostic) ---- */

/* native_gate_join_buildp (both sides, with the watch): every build processor's busy fields after T+1 and
 * T+14. X4's busy test asks the processor's busy time, its flag, and its build's progress at the frame's
 * time. Rows JOIN_BUILDP side= tick= id=<portable> at=<busy time bits> flag= busy=, then a sum. */
static int join_buildp_on;
#define JOIN_BUILDP_CLASS 10u
/* The busy test's third part brings the processor's class-0x6f ancestor to the frame's time, advancing its
 * builds from its last update. A row per class-0x6f object with that time. */
#define JOIN_BUILDP_STATION 0x6fu
#define JOIN_BUILDP_LAST 0xa58u
static void join_buildp_dump(char side, uint64_t tick) {
    if (!join_buildp_on || !world_identities) {
        return;
    }
    size_t cap = 1u << 20, at = 0;
    char *out = malloc(cap);
    if (!out) {
        return;
    }
    unsigned rows = 0, busy = 0;
    for (unsigned i = 0; i < WORLD_IDENTITY_CAPACITY && at + 256 < cap; i++) {
        const uint64_t runtime = world_identities[i].runtime;
        if (!runtime) {
            continue;
        }
        unsigned char *o = join_object(runtime);
        uintptr_t vt = 0;
        uint32_t words[8];
        if (!o || !join_read(o, &vt, 8) || !world_class_words(vt, words)) {
            continue;
        }
        /* the busy test updates the processor's class-0x6f ancestor */
        if (world_class_has(words, JOIN_BUILDP_STATION)) {
            uint64_t last = 0;
            (void)join_read(o + JOIN_BUILDP_LAST, &last, 8);
            ++rows;
            at += (size_t)snprintf(
                    out + at, cap - at,
                    "[X4LAN] NATIVE_GATE JOIN_BUILDP side=%c tick=%llu id=%llx station_last=%016llx\r\n",
                    side, (unsigned long long)tick, (unsigned long long)world_identities[i].saved,
                    (unsigned long long)last);
            continue;
        }
        if (!world_class_has(words, JOIN_BUILDP_CLASS)) {
            continue;
        }
        uint64_t bits = 0;
        unsigned char flag = 0;
        (void)join_read(o + 0x260, &bits, 8);
        (void)join_read(o + 0x504, &flag, 1);
        double d;
        memcpy(&d, &bits, 8);
        const int b = d >= -0.9999999 || flag;
        busy += (unsigned)b;
        ++rows;
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_BUILDP side=%c tick=%llu id=%llx at=%016llx flag=%u busy=%d\r\n",
                side, (unsigned long long)tick, (unsigned long long)world_identities[i].saved,
                (unsigned long long)bits, flag, b);
    }
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_BUILDP_SUM side=%c tick=%llu rows=%u busy=%u\r\n", side,
                           (unsigned long long)tick, rows, busy);
    crash_note_write(out, (int)at);
    free(out);
}

/* ---- The early refwatch, SHIPCODE and the step probe ---- */

/* native_gate_join_refwatch_from (diagnostic, a saver): the JOIN_REFWATCH fields armed from step N on, their
 * objects found by portable ID in the world identity table (snapshot objects only), applied again every 10
 * steps for new threads until the capture of T arms them through the watch; the rows show at side s. */
static void join_rw_early_probe(uint64_t completed) {
#ifndef JOIN_OWN_PLATFORM
    if (!join_rw_from || !join_rw_nspec || !world_identities || join_watch.armed ||
        completed < join_rw_from || (completed - join_rw_from) % 10u) {
        return;
    }
    if (!join_rw_veh_handle) {
        join_rw_veh_handle = AddVectoredExceptionHandler(1, join_rw_veh);
    }
    if (!join_rw_veh_handle) {
        return;
    }
    uint32_t found = 0;
    for (unsigned i = 0; i < 4u; i++) {
        uintptr_t a = 0;
        uint32_t len = 4u;
        if (i < join_rw_nspec) {
            const join_rw_spec_t *s = &join_rw_spec[i];
            unsigned char *o = NULL;
            len = s->len;
            if (s->portable == ~0ull) {
                o = join_jobe_engine(); /* the job engine */
            } else if (s->portable == ~1ull) {
                o = (unsigned char *)image; /* the image: an execution breakpoint */
            }
            join_rw_exec[i] = s->portable == ~1ull;
            for (unsigned k = 0; k < WORLD_IDENTITY_CAPACITY && !o; k++) {
                if (world_identities[k].runtime && world_identities[k].saved == s->portable) {
                    o = join_object(world_identities[k].runtime);
                }
            }
            for (uint32_t d = 0; o && s->portable != ~1ull && d < s->nderef; d++) {
                unsigned char *p = NULL;
                o = join_read(o + s->deref[d], &p, 8) ? p : NULL;
            }
            if (o) {
                a = (uintptr_t)(o + s->offset);
                found |= 1u << i;
            }
        }
        join_rw_addr[i] = a;
        join_rw_len[i] = len;
    }
    join_rw_early_found = found;
    join_rw_apply();
#else
    (void)completed;
#endif
}
/* JOIN_SHIPCODE (diagnostic, at native_gate_join_jobcnt_at's step): every created ship's code, whose hash
 * seeds the job quota draw. */
static uint64_t join_jobcnt_at; /* session/join/join.h (a tentative definition here) */
static void join_shipcode_dump(uint64_t tick) {
    if (!join_jobcnt_at || tick != join_jobcnt_at) {
        return;
    }
    static const uint32_t ships[] = {0x2b7d738u, 0x2b7feb8u, 0x2b82440u, 0x2b9bff8u, 0x2b99a88u};
    const size_t cap = 1u << 16;
    char *out = malloc(cap);
    size_t at = 0;
    if (!out) {
        return;
    }
    const unsigned total = world_hash_count + world_hash_created_count;
    for (unsigned i = world_hash_count; i < total; i++) { /* the created items */
        const world_hash_item *item = world_hash_item_at(i);
        const uint64_t runtime = item->runtime, key = item->saved;
        if (!runtime) {
            continue;
        }
        unsigned char *o = join_object(runtime);
        uintptr_t vt = 0;
        if (!o || !join_read(o, &vt, 8)) {
            continue;
        }
        unsigned k = 0;
        for (; k < 5u; k++) {
            if (vt == (uintptr_t)X4P(ships[k])) {
                break;
            }
        }
        if (k >= 5u) {
            continue;
        }
        uint64_t size = 0, capacity = 0;
        char code[64];
        unsigned char *text = o + 0x328;
        if (!join_read(o + 0x338, &size, 8) || !join_read(o + 0x340, &capacity, 8) || size >= sizeof(code)) {
            continue;
        }
        if (capacity >= 16u) {
            (void)join_read(o + 0x328, &text, 8);
        }
        if (!text || !join_read(text, code, (size_t)size)) {
            continue;
        }
        code[size] = 0;
        if (at + 128u >= cap) {
            crash_note_write(out, (int)at);
            at = 0;
        }
        at += (size_t)snprintf(out + at, cap - at,
                               "[X4LAN] NATIVE_GATE JOIN_SHIPCODE tick=%llu id=%llx code=%s"
                               "\r\n",
                               (unsigned long long)tick, (unsigned long long)key, code);
    }
    if (at) {
        crash_note_write(out, (int)at);
    }
    free(out);
}
/* refwatch_at past the span: the watched objects again (as the dump finds them), the fields armed at n-1 and
 * every 10 steps after (threads started since), the rows since the last print. */
static void join_rw_dump(uint64_t tick) {
    for (unsigned i = 0; i < join_watch.n; i++) {
        join_watch.object[i] = join_watch.runtime[i] ? join_object(join_watch.runtime[i]) : NULL;
    }
    if (tick + 1u == join_rw_at || !((tick + 1u - join_rw_at) % 10u)) {
        join_rw_arm(1);
    }
    const size_t cap = 1u << 18;
    char *out = malloc(cap);
    if (!out) {
        return;
    }
    const size_t at = join_rw_rows_text(out, cap, 'v', tick);
    if (at) {
        crash_note_write(out, (int)at);
    }
    free(out);
}
static void join_watch_probe(uint64_t completed) {
    join_rw_early_probe(completed);
    join_codew_step(completed); /* JOIN_CODEW: the code counter's changes before JOBCNT's step */
    if (join_jobcnt_at && completed == join_jobcnt_at) { /* JOIN_RSTORE at JOBCNT's step too (side c) */
        size_t cap = 1u << 20;
        char *o = malloc(cap);
        if (o) {
            const size_t at = join_rstore_dump(o, cap, 'c', completed);
            if (at) {
                crash_note_write(o, (int)at);
            }
            free(o);
        }
    }
    join_jobcnt_dump(completed);
    join_shipcode_dump(completed);
    if (!join_watch.armed || completed <= join_watch.tick) {
        return;
    }
    const uint64_t k = completed - join_watch.tick;
    if (k == 1u || (k == 14u && k <= join_watch_span)) {
        join_buildp_dump(k == 1u ? 't' : 'v', completed);
    }
    const int rw_open =
            join_rw_at && completed + 1u >= join_rw_at && completed + 1u < join_rw_at + JOIN_RW_AT_STEPS;
    if (k <= join_watch_span) {
        join_watch_dump(k == 1u ? 't' : k == 2u ? 'u' : 'v', completed);
    } else if (rw_open) {
        join_rw_dump(completed);
    }
    if (k >= join_watch_span && !rw_open && !(join_rw_at && completed + 1u < join_rw_at)) {
        join_watch.armed = 0;
        join_rw_arm(0);
    }
}
