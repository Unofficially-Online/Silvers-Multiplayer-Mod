/* UI bulk: an order given to a selection of ships reaches every player as one batch, applied at one step.
 * X4's menus call the order entry once per selected ship in one frame; the Lua core holds a click's events,
 * packs them into one record and sends it as parts; every client runs all of its events at one step.
 * Turn on: native_gate_ui_bulk_orders (a session default; needs native_gate_ui_replay).
 * Limits: one record UIBULK_RECORD_MAX bytes, UIBULK_HOLD_MAX held events; a stalled record is dropped.
 * History: docs/native/history/ui_bulk.md */

/* How it works.
 * Sender: the Lua core opens a hold at the first per-ship order entry of a click (gate.ui_bulk_hold); every
 * Lua-run event this client pushes is kept here instead of the send queue, in call order, until the core
 * closes it at the next frame: gate.ui_bulk_take hands the held events to the core, which packs them into one
 * record (native_gate_ui_replay_core.lua K.bulk_encode); gate.ui_bulk_commit cuts it into parts (op
 * UIBULK_OP_PART, Lua-run) in the queue's order; gate.ui_bulk_release sends the held events as they are.
 * An event the hold does not keep (a native op, another family's parts) first sends the held ones as they
 * are: a client's events never change order. A hold nobody closes goes out after UIBULK_HOLD_STEPS steps.
 * Every client: gate.ui_bulk_part collects a slot's parts; with the last one the record (its length and
 * FNV-64 checked) goes to the core, which runs every event at this one step, in the sender's order. A slot's
 * partial record with no part for UIBULK_RX_STALL steps is dropped on every client at the same step
 * (gate.ui_bulk_sweep); a hot join's save waits while one is partial (session/join/join/saver.h). The
 * transfer has the shape of the station plan's long batches (ui_build.h). */

/* Entry points (the Lua surface is presentation/ui/menus/lua/ui_bulk_lua.h).
 *   uibulk_arm()                         gate.ui_bulk(1), after gate.ui_replay
 *   uibulk_hold_push(op, data, length)   presentation/ui/replay/ui_replay.h uirep_push, an accepted event
 *   uibulk_take_check(tick)              ui_replay.h uirep_take, every step
 *   uibulk_event_ok(slot, data, n, why)  ui_replay.h, a received UIBULK_OP_PART
 *   uibulk_hold_set, _held_text, _commit, _release_held  gate.ui_bulk_hold/_take/_commit/_release
 *   uibulk_part(), uibulk_sweep()        gate.ui_bulk_part/_sweep, at the apply on every client
 *   uibulk_in_flight()                   session/join/join/saver.h join_boundary
 *   uibulk_status()                      gate.ui_bulk_status */

#define UIBULK_PART_HEAD 5u /* seq u8, index u16, count u16 */
#define UIBULK_CHECK 12u /* part 0: the record's length u32 and FNV-64 */
#define UIBULK_PART_DATA (UIREP_EVENT_FIT - UIBULK_PART_HEAD) /* a part is an event the queue takes */
#define UIBULK_RECORD_MAX (1u << 20) /* one record: 1 MiB (thousands of ships) */
#define UIBULK_HOLD_MAX 65536u /* events one click may hold */
#define UIBULK_HOLD_STEPS 8u /* a hold nobody closed goes out as it is */
#define UIBULK_RX_STALL 900u
_Static_assert(UIBULK_PART_DATA > UIBULK_CHECK, "part 0 carries the check and data");
_Static_assert((UIBULK_RECORD_MAX + UIBULK_CHECK) / UIBULK_PART_DATA + 1u <= 0xffffu, "part index fits u16");

typedef struct {
    unsigned char op, length, data[UIREP_EVENT_FIT];
} uibulk_event;
enum {
    UIBULK_RX_IDLE = 0,
    UIBULK_RX_PARTS = 1
};
typedef struct {
    int state;
    unsigned char seq;
    unsigned count, next, length, want_length;
    uint64_t want_hash, last_tick;
    unsigned char *buf;
} uibulk_rx;
/* The module's state: the sender's hold, every slot's record in parts, the counters of the status row. */
static struct {
    int armed;
    const char *arm_why;
    uibulk_event *hold;
    unsigned held, hold_cap;
    int holding;
    uint64_t hold_tick;
    unsigned char seq_out;
    uibulk_rx rx[PILOT_SLOTS];
    volatile LONG64 holds, held_events, released, broken, stale, batches_out, parts_out, events_out, full;
    volatile LONG64 parts_in, batches_in, torn, dropped, checks;
} uibulk = {.arm_why = "-"};

static uint64_t uibulk_check_hash(const unsigned char *b, unsigned n) {
    return pstk_fnv(b, n, 0x5549425553484f4cULL); /* "UIBUSHOL" */
}
static void uibulk_rx_clear(uibulk_rx *x) {
    free(x->buf);
    memset(x, 0, sizeof(*x));
}
/* Everything but the switch and its reason back to the start. */
static void uibulk_reset(void) {
    free(uibulk.hold);
    for (unsigned k = 0; k < PILOT_SLOTS; k++) {
        uibulk_rx_clear(&uibulk.rx[k]);
    }
    const int armed = uibulk.armed;
    const char *why = uibulk.arm_why;
    memset(&uibulk, 0, sizeof(uibulk));
    uibulk.armed = armed;
    uibulk.arm_why = why;
}
/* Arming (Lua, after gate.ui_replay): 1, or 0 and uibulk.arm_why. */
static int uibulk_arm(void) {
    if (uibulk.armed) {
        return 1;
    }
    if (!uirep_armed) {
        uibulk.arm_why = "needs_ui_replay";
        return 0;
    }
    uibulk_reset();
    uibulk.arm_why = "-";
    uibulk.armed = 1;
    return 1;
}
/* The events a hold keeps: the Lua-run ones of the order and other families; never a native op (it runs in
 * the native pass) nor another family's parts (they have their own transfer). */
static int uibulk_keeps(unsigned op) {
    return op >= UIREP_OP_LUA_FIRST && op != UIBUILD_OP_PART && op != UIFAC_OP_PART && op != UIBULK_OP_PART;
}
/* The held events into the send queue as they are (the order they were pushed in); the hold ends. */
static void uibulk_release_held(void) {
    for (unsigned i = 0; i < uibulk.held; i++) {
        const uibulk_event *h = &uibulk.hold[i];
        if (uirep_queue_count >= UIREP_QUEUE) {
            uirep_note_refusal(uirep_op_name(h->op), "queue_full");
            continue;
        }
        uirep_event *e = &uirep_queue[(uirep_queue_head + uirep_queue_count) % UIREP_QUEUE];
        e->op = h->op;
        e->length = h->length;
        memcpy(e->data, h->data, h->length);
        ++uirep_queue_count;
    }
    InterlockedExchangeAdd64(&uibulk.released, (LONG64)uibulk.held);
    uibulk.held = 0;
    uibulk.holding = 0;
}
/* Room for one more held event: 1, or 0 when the hold is at UIBULK_HOLD_MAX or out of memory. */
static int uibulk_hold_room(void) {
    if (uibulk.held < uibulk.hold_cap) {
        return 1;
    }
    unsigned cap = uibulk.hold_cap ? uibulk.hold_cap * 2u : 256u;
    if (cap > UIBULK_HOLD_MAX) {
        cap = UIBULK_HOLD_MAX;
    }
    uibulk_event *grown = uibulk.held < cap ? realloc(uibulk.hold, (size_t)cap * sizeof(*grown)) : NULL;
    if (!grown) {
        InterlockedIncrement64(&uibulk.full);
        return 0;
    }
    uibulk.hold = grown;
    uibulk.hold_cap = cap;
    return 1;
}
/* uirep_push's step for an event it accepted: 1 held, 0 not held (queue it), -1 refused (the hold is full).
 * An event the hold does not keep sends the held ones first. */
static int uibulk_hold_push(unsigned op, const unsigned char *data, unsigned length) {
    if (!uibulk.armed || !uibulk.holding) {
        return 0;
    }
    if (!uibulk_keeps(op)) {
        InterlockedIncrement64(&uibulk.broken);
        uibulk_release_held();
        return 0;
    }
    if (length > UIREP_EVENT_FIT || !uibulk_hold_room()) {
        return -1;
    }
    uibulk_event *h = &uibulk.hold[uibulk.held++];
    h->op = (unsigned char)op;
    h->length = (unsigned char)length;
    memcpy(h->data, data, length);
    InterlockedIncrement64(&uibulk.held_events);
    return 1;
}
/* gate.ui_bulk_hold(1): hold from now (1; 0 not armed or not capturing). (0): stop holding new events (what
 * is held stays for take / commit / release). */
static int uibulk_hold_set(int on) {
    if (!uibulk.armed) {
        return 0;
    }
    if (!on) {
        uibulk.holding = 0;
        return 1;
    }
    if (!uirep_armed || !pstk_capturing) {
        return 0;
    }
    if (!uibulk.holding && !uibulk.held) {
        uibulk.hold_tick = stats.issued;
        InterlockedIncrement64(&uibulk.holds);
    }
    uibulk.holding = 1;
    return 1;
}
/* A hold nobody closed (the core failed between two frames): sent as it is (uirep_take, every step). Counted
 * in issued steps (the step this client runs now, as at the hold's start), not in the section's tick, which
 * runs ahead by the input delay. */
static void uibulk_take_check(uint64_t tick) {
    (void)tick;
    if (uibulk.armed && (uibulk.holding || uibulk.held) &&
        stats.issued > uibulk.hold_tick + UIBULK_HOLD_STEPS) {
        InterlockedIncrement64(&uibulk.stale);
        uibulk_release_held();
    }
}
/* The predicted order index a held event carries: a create of the queue family answers with it (its last 4
 * bytes); 0 none. */
static uint32_t uibulk_predicted(const uibulk_event *h) {
    if (h->op != UIREP_OP_QUEUE || h->length < 7) {
        return 0;
    }
    const uirep_call_spec *c = uirep_queue_spec_of(h->data[0]);
    if (!c || c->returns != UIREP_RET_ORDER) {
        return 0;
    }
    uint32_t v = 0;
    for (unsigned b = 0; b < 4; b++) {
        v |= (uint32_t)h->data[h->length - 4u + b] << (8 * b);
    }
    return v;
}
/* The held events as text "op:hex:predicted;..." (predicted empty when none) into out (capacity bytes): its
 * length, -1 when it does not fit. */
static size_t uibulk_text_capacity(void) {
    return (size_t)uibulk.held * (2u * UIREP_EVENT_FIT + 24u) + 1u;
}
static int uibulk_held_text(char *out, size_t capacity) {
    size_t n = 0;
    for (unsigned i = 0; i < uibulk.held; i++) {
        const uibulk_event *h = &uibulk.hold[i];
        char hex[2 * UIREP_EVENT_FIT + 1], pred[16] = "";
        pilot_hex(h->data, h->length, hex);
        uint32_t p = uibulk_predicted(h);
        if (p) {
            snprintf(pred, sizeof(pred), "%u", (unsigned)p);
        }
        int more = snprintf(out + n, capacity - n, "%s%u:%s:%s", i ? ";" : "", (unsigned)h->op, hex, pred);
        if (more < 0 || (size_t)more >= capacity - n) {
            return -1;
        }
        n += (size_t)more;
    }
    return (int)n;
}
/* One part of a record into part: its head (seq, index, count; part 0 also the record's length and hash)
 * and the record's next bytes. Its length; *at moves past the bytes it carries. */
static unsigned uibulk_part_out(unsigned char *part, unsigned index, unsigned parts, unsigned char seq,
                                const unsigned char *record, unsigned length, uint64_t hash, unsigned *at) {
    unsigned n = 0;
    part[n++] = seq;
    part[n++] = (unsigned char)index;
    part[n++] = (unsigned char)(index >> 8);
    part[n++] = (unsigned char)parts;
    part[n++] = (unsigned char)(parts >> 8);
    if (!index) {
        for (unsigned b = 0; b < 4; b++) {
            part[n++] = (unsigned char)(length >> (8 * b));
        }
        for (unsigned b = 0; b < 8; b++) {
            part[n++] = (unsigned char)(hash >> (8 * b));
        }
    }
    unsigned take = UIREP_EVENT_FIT - n;
    if (take > length - *at) {
        take = length - *at;
    }
    memcpy(part + n, record + *at, take);
    *at += take;
    return n + take;
}
/* The record as parts into the send queue (the hold's events are then dropped: the record carries them).
 * The parts count, or 0 and why (too_long, room: the queue cannot take them all; nothing pushed). */
static unsigned uibulk_commit(const unsigned char *record, unsigned length, const char **why) {
    *why = NULL;
    if (!uibulk.armed) {
        *why = "not_armed";
        return 0;
    }
    if (!length || length > UIBULK_RECORD_MAX) {
        *why = "too_long";
        return 0;
    }
    const unsigned parts = (length + UIBULK_CHECK + UIBULK_PART_DATA - 1u) / UIBULK_PART_DATA;
    if (uirep_queue_count + parts > UIREP_QUEUE) {
        *why = "room";
        return 0;
    }
    const int was = uibulk.holding;
    uibulk.holding = 0;
    const unsigned char seq = ++uibulk.seq_out;
    const uint64_t hash = uibulk_check_hash(record, length);
    unsigned at = 0;
    for (unsigned index = 0; index < parts; index++) {
        unsigned char part[UIREP_EVENT_FIT];
        const unsigned n = uibulk_part_out(part, index, parts, seq, record, length, hash, &at);
        if (!uirep_push(UIBULK_OP_PART, part, n)) { /* not with the room checked; receivers drop the rest */
            uibulk.holding = was;
            *why = "push";
            return 0;
        }
    }
    InterlockedExchangeAdd64(&uibulk.events_out, (LONG64)uibulk.held);
    uibulk.held = 0;
    InterlockedIncrement64(&uibulk.batches_out);
    InterlockedExchangeAdd64(&uibulk.parts_out, (LONG64)parts);
    return parts;
}
/* The section rule of a part (every client's staging). */
static int uibulk_event_ok(unsigned slot, const unsigned char *data, unsigned n, const char **why) {
    (void)slot;
    if (!uibulk.armed || n < UIBULK_PART_HEAD + 1u || n > UIREP_EVENT_FIT) {
        *why = "ui_bulk";
        return 0;
    }
    const unsigned index = data[1] | data[2] << 8, count = data[3] | data[4] << 8;
    if (!count || index >= count || (!index && n < UIBULK_PART_HEAD + UIBULK_CHECK)) {
        *why = "ui_bulk";
        return 0;
    }
    return 1;
}
/* Part 0 of a slot's record (body: past the part head): the record's buffer made ready for count parts.
 * 1, or -2 and why (a length that does not match the count, no memory). */
static int uibulk_part_first(uibulk_rx *x, unsigned seq, unsigned count, const unsigned char *body,
                             const char **why) {
    if (x->state == UIBULK_RX_PARTS) {
        InterlockedIncrement64(&uibulk.torn);
    }
    unsigned want = 0;
    uint64_t hash = 0;
    for (unsigned b = 0; b < 4; b++) {
        want |= (unsigned)body[b] << (8 * b);
    }
    for (unsigned b = 0; b < 8; b++) {
        hash |= (uint64_t)body[4 + b] << (8 * b);
    }
    if (!want || want > UIBULK_RECORD_MAX ||
        (want + UIBULK_CHECK + UIBULK_PART_DATA - 1u) / UIBULK_PART_DATA != count) {
        uibulk_rx_clear(x);
        *why = "ui_bulk_length";
        return -2;
    }
    unsigned char *buf = x->buf;
    if (!buf || x->want_length < want) {
        free(buf);
        buf = malloc(want);
        if (!buf) {
            memset(x, 0, sizeof(*x));
            *why = "memory";
            return -2;
        }
    }
    x->buf = buf;
    x->state = UIBULK_RX_PARTS;
    x->seq = (unsigned char)seq;
    x->count = count;
    x->next = 0;
    x->length = 0;
    x->want_length = want;
    x->want_hash = hash;
    return 1;
}
/* One part at its apply (the probe's frame, every client, in the slot's order; tick the apply's step): 1 =
 * the record is whole and checked (*record, *length: the slot's buffer, valid until its next part), 0 = more
 * to come, -1 = dropped (torn, check: the same parts everywhere, so dropped everywhere), -2 = stop
 * (malformed). */
static int uibulk_part(unsigned slot, const unsigned char *data, unsigned n, uint64_t tick,
                       const unsigned char **record, unsigned *length, const char **why) {
    *why = NULL;
    if (slot < 1 || slot > PILOT_SLOTS || !uibulk_event_ok(slot, data, n, why)) {
        if (!*why) {
            *why = "ui_bulk";
        }
        return -2;
    }
    uibulk_rx *x = &uibulk.rx[slot - 1];
    const unsigned seq = data[0], index = data[1] | data[2] << 8, count = data[3] | data[4] << 8;
    const unsigned char *body = data + UIBULK_PART_HEAD;
    unsigned size = n - UIBULK_PART_HEAD;
    InterlockedIncrement64(&uibulk.parts_in);
    if (!index) {
        if (uibulk_part_first(x, seq, count, body, why) != 1) {
            return -2;
        }
        body += UIBULK_CHECK;
        size -= UIBULK_CHECK;
    } else if (x->state != UIBULK_RX_PARTS || seq != x->seq || index != x->next || count != x->count) {
        if (x->state == UIBULK_RX_PARTS) {
            InterlockedIncrement64(&uibulk.torn);
        }
        x->state = UIBULK_RX_IDLE;
        InterlockedIncrement64(&uibulk.dropped);
        *why = "torn";
        return -1;
    }
    x->last_tick = tick;
    if (size > x->want_length - x->length) {
        x->state = UIBULK_RX_IDLE;
        *why = "ui_bulk_length";
        return -2;
    }
    memcpy(x->buf + x->length, body, size);
    x->length += size;
    ++x->next;
    if (x->next < x->count) {
        return 0;
    }
    x->state = UIBULK_RX_IDLE;
    InterlockedIncrement64(&uibulk.checks);
    if (x->length != x->want_length || uibulk_check_hash(x->buf, x->length) != x->want_hash) {
        InterlockedIncrement64(&uibulk.dropped);
        *why = "check";
        return -1;
    }
    InterlockedIncrement64(&uibulk.batches_in);
    *record = x->buf;
    *length = x->length;
    return 1;
}
/* The stall sweep (every client, the probe's frame, step tick): a slot's partial record with no part for
 * UIBULK_RX_STALL steps is dropped, the same at the same step everywhere. The dropped slots as a mask. */
static unsigned uibulk_sweep(uint64_t tick) {
    unsigned mask = 0;
    for (unsigned k = 0; uibulk.armed && k < PILOT_SLOTS; k++) {
        uibulk_rx *x = &uibulk.rx[k];
        if (x->state != UIBULK_RX_PARTS || tick < x->last_tick + UIBULK_RX_STALL) {
            continue;
        }
        x->state = UIBULK_RX_IDLE;
        InterlockedIncrement64(&uibulk.torn);
        InterlockedIncrement64(&uibulk.dropped);
        mask |= 1u << k;
    }
    return mask;
}
/* A slot whose record is partial (a hot join's save waits: the joiner would miss its first parts). 1 + its
 * index, 0 none. */
static unsigned uibulk_in_flight(void) {
    if (!uibulk.armed) {
        return 0;
    }
    for (unsigned k = 0; k < PILOT_SLOTS; k++) {
        if (uibulk.rx[k].state == UIBULK_RX_PARTS) {
            return k + 1;
        }
    }
    return 0;
}
static int uibulk_status(char *out, size_t capacity) {
    unsigned partial = 0;
    for (unsigned k = 0; k < PILOT_SLOTS; k++) {
        partial += uibulk.rx[k].state == UIBULK_RX_PARTS;
    }
    return snprintf(
            out, capacity,
            "ui_bulk=%s holding=%d held=%u holds=%lld held_events=%lld batches_out=%lld parts_out=%lld "
            "events_out=%lld released=%lld broken=%lld stale=%lld full=%lld parts_in=%lld "
            "batches_in=%lld partial=%u torn=%lld dropped=%lld why=%s",
            uibulk.armed ? "armed" : "off", uibulk.holding, uibulk.held, (long long)uibulk.holds,
            (long long)uibulk.held_events, (long long)uibulk.batches_out, (long long)uibulk.parts_out,
            (long long)uibulk.events_out, (long long)uibulk.released, (long long)uibulk.broken,
            (long long)uibulk.stale, (long long)uibulk.full, (long long)uibulk.parts_in,
            (long long)uibulk.batches_in, partial, (long long)uibulk.torn, (long long)uibulk.dropped,
            uibulk.arm_why);
}
