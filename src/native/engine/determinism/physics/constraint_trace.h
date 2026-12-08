/* Constraint trace: the fixture ships' contact constraints as Jolt's velocity solve takes them.
 * Island order's sort stub calls it after each island's sort; it keeps each constraint with a fixture
 * body raw. The probe drains them as CONSTRAINT rows: the setup, and the lambdas the solve stored.
 * Use it when a collision is solved a few ulps apart: equal setups with other lambdas put the
 * difference in the iterations, other setups in AddContactConstraint. Both gates print the same text.
 * Turn on: native_gate_constraint_diag (diagnostic, off by default). Limits: 512 rows.
 * History: docs/native/history/constraint_trace.md */

/* Entry points.
 *   ctrace_capture(begin, end, array, tick)   island order's sort stub, job threads
 *   ctrace_rows_held(), ctrace_row_text(i)    the probe's drain after the frame (Lua gate.constraint)
 *   ctrace_clear()                            the same drain, between ticks (Lua gate.constraint_clear)
 *   ctrace_status(out, size)                  part of island order's status
 * The including gate sets ctrace_on and ctrace_actor: a fixture actor 1..12 for a body, 100 + k for
 * the motion watch's ship k, else 0. A failure counts in ctrace_failures: island order stops with its
 * reason 215 at the next tick check.
 * The Lua methods are in determinism/physics/lua/constraint_trace_lua.h. */

/* ---- Rows and state ---- */

#define CTRACE_STRIDE 0x360u
#define CTRACE_POINTS 4u
#define CTRACE_POINT 0xc8u
#define CTRACE_ROWS 512u
typedef struct {
    uint64_t tick, ordinal;
    uint32_t index, size, actor[2], body_id[2];
    unsigned char c[CTRACE_STRIDE];
} ctrace_row;
static ctrace_row ctrace_rows[CTRACE_ROWS];
static volatile LONG64 ctrace_claimed, ctrace_ordinal, ctrace_failures, ctrace_seen;
static uint32_t ctrace_count; /* rows readable, set on the UI thread from the claims */
static int ctrace_on;
static unsigned (*ctrace_actor)(const unsigned char *body);

/* ---- Capture, on the job threads ---- */

/* After the island's sort: every constraint of [begin, end) with a fixture body. Rows are claimed atomically
 * because a job thread may solve. */
static void ctrace_capture(const uint32_t *begin, const uint32_t *end, const unsigned char *array,
                           uint64_t tick) {
    if (!ctrace_on || !ctrace_actor || !begin || end < begin || !array) {
        return;
    }
    for (const uint32_t *i = begin; i < end; i++) {
        const unsigned char *c = array + (size_t)*i * CTRACE_STRIDE;
        unsigned char *body[2] = {NULL, NULL};
        unsigned actor[2];
        InterlockedIncrement64(&ctrace_seen);
        if (!read_local(c, body, 16)) {
            InterlockedIncrement64(&ctrace_failures);
            continue;
        }
        actor[0] = body[0] ? ctrace_actor(body[0]) : 0u;
        actor[1] = body[1] ? ctrace_actor(body[1]) : 0u;
        if (!actor[0] && !actor[1]) {
            continue;
        }
        const LONG64 slot = InterlockedIncrement64(&ctrace_claimed) - 1;
        if (slot < 0 || slot >= (LONG64)CTRACE_ROWS) {
            InterlockedIncrement64(&ctrace_failures);
            continue;
        }
        ctrace_row *r = &ctrace_rows[slot];
        memset(r, 0, sizeof(*r));
        r->tick = tick;
        r->ordinal = (uint64_t)InterlockedIncrement64(&ctrace_ordinal);
        r->index = (uint32_t)(i - begin);
        r->size = (uint32_t)(end - begin);
        r->actor[0] = actor[0];
        r->actor[1] = actor[1];
        if (!read_local(c, r->c, CTRACE_STRIDE) ||
            (body[0] && !read_local(body[0] + 0x70, &r->body_id[0], 4)) ||
            (body[1] && !read_local(body[1] + 0x70, &r->body_id[1], 4))) {
            memset(r->c, 0, sizeof(r->c));
            InterlockedIncrement64(&ctrace_failures);
        }
    }
}

/* ---- Text and drain, on the UI thread ---- */

/* The words as 8 hex digits each, while the row fits. */
static void ctrace_put_words(status_row *row, const unsigned char *p, unsigned words) {
    for (unsigned i = 0; i < words && status_fits(row); i++) {
        uint32_t w;
        memcpy(&w, p + 4u * i, 4);
        status_append_hex_digits(row, w, 8);
    }
}
/* One row: tick, ordinal, index, size, body1 and body2 (actor:BodyID), key, count, the head's 9 words,
 * then per point its three parts (48 words) and its cached point (9 words: positions, lambdas; or none).
 * The cached point is read now: the probe drains after the step, and that cache lives until the step
 * after next. Pointers and padding never reach the text. */
static int ctrace_text(const ctrace_row *r, char *out, size_t size) {
    uint64_t key;
    uint32_t count;
    memcpy(&key, r->c + 0x10, 8);
    memcpy(&count, r->c + 0x38, 4);
    if (count > CTRACE_POINTS) {
        count = 0;
    }
    status_row row = status_begin(out, size);
    status_u64(&row, "tick", r->tick);
    status_u64(&row, "ordinal", r->ordinal);
    status_uint(&row, "index", r->index);
    status_uint(&row, "size", r->size);
    status_key(&row, "body1");
    status_append_uint(&row, r->actor[0]);
    status_append_text(&row, ":");
    status_append_hex_digits(&row, r->body_id[0], 8);
    status_key(&row, "body2");
    status_append_uint(&row, r->actor[1]);
    status_append_text(&row, ":");
    status_append_hex_digits(&row, r->body_id[1], 8);
    status_hex64(&row, "key", key);
    status_uint(&row, "count", count);
    status_key(&row, "head");
    ctrace_put_words(&row, r->c + 0x18, 9);
    for (uint32_t k = 0; k < count && status_fits(&row); k++) {
        const unsigned char *point = r->c + 0x40 + CTRACE_POINT * k;
        unsigned char *cached = NULL, cache[36];
        status_key_indexed(&row, "point", k);
        ctrace_put_words(&row, point, 48);
        if (!status_fits(&row)) {
            break;
        }
        memcpy(&cached, point + 0xc0, 8);
        status_key_indexed(&row, "cached", k);
        if (cached && read_local(cached, cache, sizeof(cache))) {
            ctrace_put_words(&row, cache, 9);
        } else if (status_fits(&row)) {
            status_append_text(&row, "none");
        }
    }
    return status_end(&row);
}
/* The probe's drain: index 0 the rows held (the claims so far, at most CTRACE_ROWS), 1.. a row's text. */
static int ctrace_row_text(uint64_t index, char *out, size_t size) {
    if (index == 0 || index > ctrace_count) {
        return 0;
    }
    return ctrace_text(&ctrace_rows[index - 1], out, size);
}
static uint32_t ctrace_rows_held(void) {
    const LONG64 claimed = InterlockedCompareExchange64(&ctrace_claimed, 0, 0);
    ctrace_count = claimed < (LONG64)CTRACE_ROWS ? (uint32_t)claimed : CTRACE_ROWS;
    return ctrace_count;
}
/* Between ticks only (the probe drains after the frame): no step is running then. */
static void ctrace_clear(void) {
    InterlockedExchange64(&ctrace_claimed, 0);
    ctrace_count = 0;
}
static int ctrace_status(char *out, size_t size) {
    status_row row = status_begin(out, size);
    status_int(&row, "on", ctrace_on);
    status_i64(&row, "seen", ctrace_seen);
    status_i64(&row, "claimed", ctrace_claimed);
    status_i64(&row, "failures", ctrace_failures);
    return status_end(&row);
}
