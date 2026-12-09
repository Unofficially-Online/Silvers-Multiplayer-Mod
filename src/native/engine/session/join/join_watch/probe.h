/* Join watch part: the watch's sides, span and step probe. Included by session/join/join_watch.h only. */

/* ---- The watch's sides and span ---- */

/* The saver: the watched objects' runtime IDs from its ID table, then the rows of T. */
static void join_watch_session(const join_tables *t, uint64_t tick) {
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
    if (!join_watch.armed || completed <= join_watch.tick) {
        return;
    }
    const uint64_t k = completed - join_watch.tick;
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
