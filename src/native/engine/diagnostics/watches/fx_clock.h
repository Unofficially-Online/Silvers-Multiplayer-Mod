/* Fx clock: the clocks a drawn frame's effects are animated by, one FX_CLOCK row a status tick (diagnostic).
 * The game time moves once a step while frames are drawn faster, so what X4 animates from it moves in steps.
 * Use it to see whether effects, scan pulses and fades move in every drawn frame or only at a step.
 * Turn on: native_gate_fx_clock = true, off by default. The probe arms it at its first row.
 * Limits: client local and changes nothing X4 computes. Shares the effect draw slot with the display clock.
 * History: docs/native/history/fx_clock.md */

/* How it works.
 * In slot 10 of each drawn frame it notes the drawing thread's game time, X4's real time and the render
 * delta, and walks the camera zone's tree in the drawn bank for effects: their age and X4's own fade factor
 * against the frame before. Effects a long-range scan spawned are counted apart. The display clock's wrapper
 * in the effects' draw slot (presentation/render/display_clock.h) has each draw call counted here. */

/* Entry points (callers named).
 * The gate.* methods are in diagnostics/watches/lua/fx_clock_lua.h.
 *   fxc_arm(on)                lua_fx_clock_arm: the probe arms it at its first row
 *   fxc_render()               presentation/render/render_rng.h, slot 10 of every drawn frame
 *   fxc_send_note(time)        presentation/ui/scan_long.h: a long-range scan sent at that game time
 *   fxc_draw_note(self)        presentation/render/display_clock.h's effect draw counter, while armed
 *   fxc_status(out, size)      lua_fx_clock_status: the FX_CLOCK row */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_fx_clock         diagnostic, off: true arms the rows at the probe's first status tick
 *   native_gate_display_clock    on in every session: the other user of the effect draw slot
 *   Stop reason: none. A draw slot that cannot be swapped counts in faults=.
 *   Status: fxc_status, the FX_CLOCK row (srow name fx_clock_status). */

/* ---- X4 facts ---- */

#define FXC_FADE_SLOT 862u /* U::EffectObject's fade factor at the thread's game time */
#define FXC_FADE_FN 0xd7a230u
#define FXC_START 0x268u /* double: the effect's start (game time) */
#define FXC_READ_BANK 0x38f4ee0u /* the MoveWorker's read bank (presentation/render/render_display.h) */
#define FXC_RENDER_DELTA 0x6adfb88u /* float g_RenderRealDelta */
#define FXC_MAX 1024u /* effects followed per frame */
#define FXC_HASH 2048u /* power of two, > FXC_MAX */
#define FXC_SENDS 8u
#define FXC_DEPTH 3 /* the zone's children, theirs and theirs */
#define FXC_NODES 8192u
#define FXC_CREATOR_VT 0x2c3b3c0u /* U::EffectObjectCreator */
#define FXC_SEEN_HASH 4096u /* effects followed by the slot 693 counter (power of two) */

/* ---- State ---- */

/* An effect seen in a drawn frame: its age, its fade (-1 unknown), whether a scan spawned it. */
typedef struct {
    const void *key;
    double age;
    float phase;
    unsigned char pulse;
} fxc_item;
/* The effects of this frame and the frame before; MoveWorker in slot 10 writes, the status reads. No lock. */
static fxc_item fxc_items[2][FXC_MAX];
static unsigned fxc_count[2], fxc_gen;
static int fxc_hash[2][FXC_HASH]; /* index+1 into fxc_items[gen], 0 empty */
static double fxc_last_t, fxc_last_real;
static int fxc_have_last;
/* The game times of the last scan sends: written where the scan is sent. */
static double fxc_sends[FXC_SENDS];
static unsigned fxc_send_next;
static uint64_t fxc_sends_noted;
/* The row's counters: MoveWorker in slot 10 writes, the UI thread reads. */
static uint64_t fxc_walk_zone, fxc_walk_max, fxc_walk_capped, fxc_creators_max, fxc_rdelta_zero,
        fxc_rdelta_not, fxc_frames, fxc_kind[3], fxc_t_moved, fxc_t_still, fxc_t_back, fxc_still_kind[3],
        fxc_real_moved, fxc_real_still;
static uint64_t fxc_fx_frames, fxc_fx_max, fxc_fx_seen, fxc_age[4], fxc_phase[3], fxc_pulse_seen,
        fxc_pulse_age[4], fxc_pulse_phase[3], fxc_faults;
/* Tests: the effects of a frame and the clocks instead of X4's. */
static unsigned (*fxc_source_test)(fxc_item *out, unsigned capacity, double now);

/* ---- Scan sends ---- */

/* A scan send at the thread's game time t (presentation/ui/scan_long.h, before the scan's spawn). */
static void fxc_send_note(double t) {
    if (!fxc_armed) {
        return;
    }
    fxc_sends[fxc_send_next++ % FXC_SENDS] = t;
    ++fxc_sends_noted;
}
/* An effect that started at one of the last sends' game times is a scan pulse. */
static int fxc_is_pulse(double start) {
    const unsigned n = fxc_sends_noted < FXC_SENDS ? (unsigned)fxc_sends_noted : FXC_SENDS;
    for (unsigned i = 0; i < n; i++) {
        if (fabs(fxc_sends[i] - start) < 1e-6) {
            return 1;
        }
    }
    return 0;
}

/* ---- The effects of a frame ---- */

/* The hash slot of an effect: open addressing in a power-of-two table. */
static unsigned fxc_slot_of(const void *key) {
    return (unsigned)(((uintptr_t)key >> 4) * 2654435761u) & (FXC_HASH - 1u);
}
static const fxc_item *fxc_find(unsigned gen, const void *key) {
    for (unsigned h = fxc_slot_of(key), probe = 0; probe < FXC_HASH;
         probe++, h = (h + 1u) & (FXC_HASH - 1u)) {
        const int at = fxc_hash[gen][h];
        if (!at) {
            return NULL;
        }
        if (fxc_items[gen][at - 1].key == key) {
            return &fxc_items[gen][at - 1];
        }
    }
    return NULL;
}
static void fxc_insert(unsigned gen, unsigned index) {
    for (unsigned h = fxc_slot_of(fxc_items[gen][index].key), probe = 0; probe < FXC_HASH;
         probe++, h = (h + 1u) & (FXC_HASH - 1u)) {
        if (!fxc_hash[gen][h]) {
            fxc_hash[gen][h] = (int)index + 1;
            return;
        }
    }
}
/* One component of the walk: an effect is taken; the walk goes on into its children (depth levels left). */
typedef struct {
    fxc_item *out;
    unsigned capacity, n, visited, creators;
    double now;
    const void *effect_vt, *creator_vt, *fade_fn;
    unsigned bank;
} fxc_walk_t;
static void fxc_visit(fxc_walk_t *w, unsigned char *object, int depth) {
    void **vtable = NULL;
    if (w->visited >= FXC_NODES || !object || !sample_read(object, &vtable, 8)) {
        return;
    }
    ++w->visited;
    if ((const void *)vtable == w->creator_vt) {
        ++w->creators;
    }
    if ((const void *)vtable == w->effect_vt && w->n < w->capacity) {
        double start = 0;
        void *fade = NULL;
        if (sample_read(object + FXC_START, &start, 8) && isfinite(start)) {
            fxc_item *item = &w->out[w->n++];
            item->key = object;
            item->age = w->now - start;
            item->pulse = (unsigned char)fxc_is_pulse(start);
            item->phase = -1.0f;
            if (sample_read((unsigned char *)vtable + FXC_FADE_SLOT * 8u, &fade, 8) && fade == w->fade_fn) {
                __try {
                    item->phase = ((float (*)(void *, float))fade)(object, 1.0f);
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                    ++fxc_faults;
                }
            }
        }
    }
    if (depth <= 0) {
        return;
    }
    unsigned char *kids = NULL;
    uint64_t count = 0;
    if (!rdisp_children_of(object, w->bank, &kids, &count)) {
        return;
    }
    for (uint64_t c = 0; c < count && w->visited < FXC_NODES; c++) {
        unsigned char *child = NULL;
        if (sample_read(kids + 8 * c, &child, 8) && child) {
            fxc_visit(w, child, depth - 1);
        }
    }
}
/* X4's effects in the camera zone's tree in the drawn bank: age at now and X4's own fade factor. */
static unsigned fxc_source_native(fxc_item *out, unsigned capacity, double now) {
    unsigned bank = 2;
    unsigned char *camera = NULL, *table = NULL, *entries = NULL, *anchor = NULL, *zone = NULL;
    uint64_t count = 0;
    if (!sample_read(X4P(FXC_READ_BANK), &bank, 4) || bank > 1 ||
        !rdisp_table(bank, &camera, &table, &entries, &count, &anchor)) {
        return 0;
    }
    for (unsigned i = 1; i < count && !zone; i++) {
        unsigned char *key = NULL;
        if (sample_read(entries + (size_t)i * RDISP_ENTRY, &key, 8) && key && rdisp_is_zone(key)) {
            zone = key;
        }
    }
    if (!zone) {
        return 0;
    }
    fxc_walk_t w = {out, capacity, 0, 0, 0, now, X4P(FXC_EFFECT_VT), X4P(FXC_CREATOR_VT), X4P(FXC_FADE_FN),
                    bank};
    unsigned char *kids = NULL;
    uint64_t children = 0;
    if (rdisp_children_of(zone, bank, &kids, &children)) {
        for (uint64_t c = 0; c < children && w.visited < FXC_NODES; c++) {
            unsigned char *child = NULL;
            if (sample_read(kids + 8 * c, &child, 8) && child) {
                fxc_visit(&w, child, FXC_DEPTH - 1);
            }
        }
    }
    ++fxc_walk_zone;
    if (w.visited > fxc_walk_max) {
        fxc_walk_max = w.visited;
    }
    if (w.visited >= FXC_NODES) {
        ++fxc_walk_capped;
    }
    if (w.creators > fxc_creators_max) {
        fxc_creators_max = w.creators;
    }
    return w.n;
}

/* ---- Per frame ---- */

/* One effect in two consecutive frames: did its age and, while fading, its fade move? */
static void fxc_pair(uint64_t age[4], uint64_t phase[3], const fxc_item *was, const fxc_item *now) {
    const double d = now->age - was->age;
    ++age[0];
    if (d > 1e-9) {
        ++age[1];
    } else if (d < -1e-9) {
        ++age[3];
    } else {
        ++age[2];
    }
    const int fading = (was->phase > 0.0f && was->phase < 1.0f) || (now->phase > 0.0f && now->phase < 1.0f);
    if (fading) {
        ++phase[0];
        if (now->phase != was->phase) {
            ++phase[1];
        } else {
            ++phase[2];
        }
    }
}
/* One drawn frame: t the drawing thread's game time, real X4's real time.
 * kind: 0 step frame, 1 midstep, 2 render-only. */
static void fxc_observe(double t, double real, int kind) {
    ++fxc_frames;
    ++fxc_kind[kind];
    if (fxc_have_last) {
        if (t > fxc_last_t) {
            ++fxc_t_moved;
        } else if (t < fxc_last_t) {
            ++fxc_t_back;
        } else {
            ++fxc_t_still;
            ++fxc_still_kind[kind];
        }
        if (real != fxc_last_real) {
            ++fxc_real_moved;
        } else {
            ++fxc_real_still;
        }
    }
    fxc_last_t = t;
    fxc_last_real = real;
    fxc_have_last = 1;
    const unsigned was = fxc_gen, next = fxc_gen ^ 1u;
    unsigned n = 0;
    __try {
        n = fxc_source_test ? fxc_source_test(fxc_items[next], FXC_MAX, t)
                            : fxc_source_native(fxc_items[next], FXC_MAX, t);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ++fxc_faults;
        n = 0;
    }
    memset(fxc_hash[next], 0, sizeof(fxc_hash[next]));
    for (unsigned i = 0; i < n; i++) {
        const fxc_item *item = &fxc_items[next][i],
                       *before = fxc_count[was] ? fxc_find(was, item->key) : NULL;
        fxc_insert(next, i);
        if (!before) {
            ++fxc_fx_seen;
            if (item->pulse) {
                ++fxc_pulse_seen;
            }
            continue;
        }
        fxc_pair(fxc_age, fxc_phase, before, item);
        if (item->pulse) {
            fxc_pair(fxc_pulse_age, fxc_pulse_phase, before, item);
        }
    }
    fxc_count[next] = n;
    fxc_gen = next;
    if (n) {
        ++fxc_fx_frames;
        if (n > fxc_fx_max) {
            fxc_fx_max = n;
        }
    }
}

/* ---- Inside the draw call (slot 693) ---- */

/* One row per effect drawn lately: the frame it was last drawn in, its age and fade then. */
typedef struct {
    const void *key;
    uint64_t frame;
    double age;
    float fade;
} fxc_seen_t;
static fxc_seen_t fxc_seen_tab[FXC_SEEN_HASH];
/* The counter's figures: the MoveWorker in slot 10 writes, the status reads. */
static uint64_t fxc_seen_frames, fxc_seen_t_moved, fxc_seen_t_still, fxc_seen_t_back, fxc_seen_last_frame;
static double fxc_seen_last_t;
static int fxc_seen_have_t;
static uint64_t fxc_e693[6], fxc_f693[3], fxc_p693[3];
/* One draw call of an effect, in slot 10 on the MoveWorker: the time, age and fade it sees. */
static void fxc_draw_note(void *self) {
    if (!fxc_armed || GetCurrentThreadId() != ui_thread ||
        !InterlockedCompareExchange(&render_rng_in_slot, 0, 0)) {
        return;
    }
    const double *now = animc_now();
    if (!now) {
        return;
    }
    const double t = *now;
    const uint64_t frame = fxc_frames;
    /* The frame's first call: the time the readers see in this drawn frame. */
    if (frame != fxc_seen_last_frame) {
        ++fxc_seen_frames;
        if (fxc_seen_have_t && fxc_seen_last_frame + 1 == frame) {
            if (t > fxc_seen_last_t) {
                ++fxc_seen_t_moved;
            } else if (t < fxc_seen_last_t) {
                ++fxc_seen_t_back;
            } else {
                ++fxc_seen_t_still;
            }
        }
        fxc_seen_last_frame = frame;
        fxc_seen_last_t = t;
        fxc_seen_have_t = 1;
    }
    double start = 0;
    void **vtable = NULL;
    void *fade_fn = NULL;
    float fade = -1.0f;
    ++fxc_e693[0];
    if (!sample_read((unsigned char *)self + FXC_START, &start, 8) || !isfinite(start)) {
        return;
    }
    if (sample_read(self, &vtable, 8) && vtable &&
        sample_read((unsigned char *)vtable + FXC_FADE_SLOT * 8u, &fade_fn, 8) &&
        fade_fn == X4P(FXC_FADE_FN)) {
        __try {
            fade = ((float (*)(void *, float))fade_fn)(self, 1.0f);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ++fxc_faults;
        }
    }
    const double age = t - start;
    const int pulse = fxc_is_pulse(start);
    unsigned h = fxc_slot_of(self) & (FXC_SEEN_HASH - 1u), probe = 0;
    for (; probe < FXC_SEEN_HASH; probe++, h = (h + 1u) & (FXC_SEEN_HASH - 1u)) {
        fxc_seen_t *e = &fxc_seen_tab[h];
        if (e->key == self) {
            break;
        }
        /* empty, or not drawn for two frames: reused */
        if (!e->key || e->frame + 2 < frame) {
            e->key = self;
            e->frame = 0;
            break;
        }
    }
    if (probe == FXC_SEEN_HASH) {
        return;
    }
    fxc_seen_t *e = &fxc_seen_tab[h];
    if (e->frame == frame) {
        return; /* drawn twice in one frame (two views): the first counts */
    }
    if (!e->frame) {
        ++fxc_e693[1];
    } else if (e->frame + 1 == frame) {
        const double d = age - e->age;
        ++fxc_e693[2];
        if (d > 1e-9) {
            ++fxc_e693[3];
        } else if (d < -1e-9) {
            ++fxc_e693[5];
        } else {
            ++fxc_e693[4];
        }
        if ((e->fade > 0.0f && e->fade < 1.0f) || (fade > 0.0f && fade < 1.0f)) {
            ++fxc_f693[0];
            if (fade != e->fade) {
                ++fxc_f693[1];
            } else {
                ++fxc_f693[2];
            }
        }
        if (pulse) {
            ++fxc_p693[0];
            if (d > 1e-9) {
                ++fxc_p693[1];
            } else {
                ++fxc_p693[2];
            }
        }
    }
    e->frame = frame;
    e->age = age;
    e->fade = fade;
}

/* ---- Arm, the frame hook and status ---- */

/* gate.fx_clock_arm(on): the rows and this user's hold on the draw slot. */
static void fxc_arm(int on) {
    if (on && !fxc_armed) {
        fxc_armed = 1;
        if (!fxc_draw_use(FXC_DRAW_USER_FX, 1)) {
            ++fxc_faults;
        }
    } else if (!on && fxc_armed) {
        fxc_draw_use(FXC_DRAW_USER_FX, 0);
        fxc_armed = 0;
    }
}
/* Slot 10's wrapper (presentation/render/render_rng.h), on the MoveWorker before X4's render. */
static void fxc_render(void) {
    if (!fxc_armed) {
        return;
    }
    const double *now = animc_now();
    if (!now) {
        return;
    }
    double real = 0;
    sample_read(X4P(REAL_RVA), &real, 8);
    float delta = -1.0f;
    if (sample_read(X4P(FXC_RENDER_DELTA), &delta, 4)) {
        if (delta == 0.0f) {
            ++fxc_rdelta_zero;
        } else {
            ++fxc_rdelta_not;
        }
    }
    const int kind = InterlockedCompareExchange(&rmid_open, 0, 0)       ? 1
                     : InterlockedCompareExchange(&rf_frame_open, 0, 0) ? 2
                                                                        : 0;
    fxc_observe(*now, real, kind);
}
/* fxc_status's fields armed= to fx= */
static void fxc_status_armed(status_row *row) {
    status_int(row, "armed", fxc_armed);
    status_u64(row, "frames", fxc_frames);
    status_key(row, "kinds");
    status_append_u64(row, fxc_kind[0]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_kind[1]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_kind[2]);
    status_key(row, "t");
    status_append_u64(row, fxc_t_moved);
    status_append_text(row, "/");
    status_append_u64(row, fxc_t_still);
    status_append_text(row, "/");
    status_append_u64(row, fxc_t_back);
    status_key(row, "still");
    status_append_u64(row, fxc_still_kind[0]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_still_kind[1]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_still_kind[2]);
    status_key(row, "real");
    status_append_u64(row, fxc_real_moved);
    status_append_text(row, "/");
    status_append_u64(row, fxc_real_still);
    status_key(row, "rdelta");
    status_append_u64(row, fxc_rdelta_zero);
    status_append_text(row, "/");
    status_append_u64(row, fxc_rdelta_not);
    status_key(row, "fx");
    status_append_u64(row, fxc_fx_frames);
    status_append_text(row, "/");
    status_append_u64(row, fxc_fx_max);
    status_append_text(row, "/");
    status_append_u64(row, fxc_fx_seen);
}
/* fxc_status's fields age= to creators= */
static void fxc_status_age(status_row *row) {
    status_key(row, "age");
    status_append_u64(row, fxc_age[0]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_age[1]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_age[2]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_age[3]);
    status_key(row, "phase");
    status_append_u64(row, fxc_phase[0]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_phase[1]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_phase[2]);
    status_key(row, "pulse");
    status_append_u64(row, fxc_pulse_seen);
    status_append_text(row, "/");
    status_append_u64(row, fxc_pulse_age[0]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_pulse_age[1]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_pulse_age[2]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_pulse_age[3]);
    status_key(row, "pulse_phase");
    status_append_u64(row, fxc_pulse_phase[0]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_pulse_phase[1]);
    status_append_text(row, "/");
    status_append_u64(row, fxc_pulse_phase[2]);
    status_u64(row, "sends", fxc_sends_noted);
    status_u64(row, "faults", fxc_faults);
    status_key(row, "walk");
    status_append_u64(row, fxc_walk_zone);
    status_append_text(row, "/");
    status_append_u64(row, fxc_walk_max);
    status_append_text(row, "/");
    status_append_u64(row, fxc_walk_capped);
    status_u64(row, "creators", fxc_creators_max);
}
static int fxc_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    fxc_status_armed(&row);
    fxc_status_age(&row);
    status_key(&row, "seen");
    status_append_u64(&row, fxc_seen_frames);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_seen_t_moved);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_seen_t_still);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_seen_t_back);
    status_key(&row, "e693");
    status_append_u64(&row, fxc_e693[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_e693[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_e693[2]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_e693[3]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_e693[4]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_e693[5]);
    status_key(&row, "f693");
    status_append_u64(&row, fxc_f693[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_f693[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_f693[2]);
    status_key(&row, "p693");
    status_append_u64(&row, fxc_p693[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_p693[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, fxc_p693[2]);
    status_int(&row, "draw", fxc_draw_slot != NULL);
    return status_end(&row);
}
