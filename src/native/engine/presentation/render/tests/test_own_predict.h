/* Own-ship display prediction (presentation/render/own_predict.h): features from stock records, the command and
 * response models, observe mode end to end on fake engine memory with two stock slots (the own one
 * with every pending record, the other one's records arriving two ticks late), the correction policy
 * (smooth decay, snap, reset causes, the lead ramp at travel speed, impulses not fitted), present mode
 * through the real render_rng_execute, arming refusals and worst-case widths. The truth ship is
 * independent of the code under test: its own control fold, a key ramp, a throttle integrator and an
 * acceleration-limited response the linear model cannot represent exactly. */
#define TOPR_DELAY 3u
#define TOPR_ARRIVAL 2u /* slot 2's records reach this client two ticks after their capture */
typedef struct {
    float yaw, pitch, cursor[3];
    unsigned char roll_left, roll_right, acc, dec, strafe_left, strafe_right;
} topr_controls;
static struct {
    topr_controls k[2];
    double u[2][OPRED_CHANNELS], v[2][6], kick[2][6], push[2];
    predict_pose pose[2];
    unsigned char staged[2][PSTK_RING][PSTK_BYTES_MAX];
    unsigned staged_length[2][PSTK_RING];
    unsigned render_overwrite, render_throw, render_calls, render_seen[2], check_writes;
    float render_floats[2][32];
    int render_owned[2];
    unsigned frozen; /* frozen: slot 1's block keeps its floats (the ship stands) */
    unsigned stale;
    unsigned solver_calls; /* own_solver's place in test_opred_observe: its calls */
    float held
            [2]
            [32]; /* stale: slot 1's block keeps the previous step's floats on even ticks (a highway's samples) */
} topr;
static unsigned char topr_ship[2][0x300], topr_respawn[0x300], topr_zone[2][16];
static __attribute__((aligned(16))) float topr_block[2][2][32]; /* ship, bank */
static __attribute__((aligned(16))) float topr_foreign[32];
static double topr_clamp(double x, double lo, double hi) {
    return x < lo ? lo : x > hi ? hi : x;
}
/* The truth's own fold of the stock events (not opred_fold). */
static void topr_apply(topr_controls *k, const pstk_record *r) {
    for (unsigned i = 0; i < r->count; i++) {
        const pstk_event *e = &r->events[i];
        float f;
        memcpy(&f, &e->value, 4);
        if (e->kind == PSTK_RANGE && e->id == 1) {
            k->yaw = f;
        } else if (e->kind == PSTK_RANGE && e->id == 2) {
            k->pitch = f;
        } else if (e->kind == PSTK_STATE) {
            unsigned char on = e->value != 0;
            if (e->id == 0x70) {
                k->roll_left = on;
            } else if (e->id == 0x71) {
                k->roll_right = on;
            } else if (e->id == 0xd) {
                k->acc = on;
            } else if (e->id == 0xe) {
                k->dec = on;
            } else if (e->id == 3) {
                k->strafe_left = on;
            } else if (e->id == 2) {
                k->strafe_right = on;
            }
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        k->cursor[i] = (r->flags & PSTK_FLAG_CURSOR) ? r->cursor[i] : 0.0f;
    }
}
/* The processed channels: mouse and stick add up (clamped), a roll key ramp, a throttle integrator, strafe. */
static void topr_commands(unsigned s) {
    const topr_controls *k = &topr.k[s];
    double *u = topr.u[s];
    u[0] = topr_clamp((double)k->cursor[0] + (double)k->yaw, -1, 1);
    u[1] = topr_clamp((double)k->cursor[1] + (double)k->pitch, -1, 1);
    u[2] += 0.25 * ((double)k->roll_right - (double)k->roll_left - u[2]);
    u[3] = topr_clamp(u[3] + 0.03 * ((double)k->acc - (double)k->dec), 0, 1);
    u[4] = (double)k->strafe_right - (double)k->strafe_left;
    u[5] = u[6] = 0;
}
/* The ship: per axis a first-order response, acceleration limited. */
static void topr_respond(unsigned s) {
    static const double gain[6] = {0.2, 0.2, 0.15, 0.3, 0.3, 0.25}, acc[6] = {1.0, 1.0, 3.0, 0.1, 0.08, 0.15};
    const double *u = topr.u[s];
    double target[6] = {50 * u[4], 0, 300 * u[3], 1.2 * u[1], 1.0 * u[0], 2.0 * u[2]}, *v = topr.v[s];
    for (unsigned i = 0; i < 6; i++) {
        v[i] += topr_clamp(gain[i] * (target[i] - v[i]), -acc[i], acc[i]) + topr.kick[s][i];
        topr.kick[s][i] = 0;
    }
    v[2] += topr.push[s];
    predict_advance(&topr.pose[s], v, PREDICT_DT);
}
/* Scripted input of slot s+1 captured at c: mouse steering every tick, edges on keys and the stick. */
static void topr_script(unsigned s, uint64_t c, pstk_record *r) {
    memset(r, 0, sizeof(*r));
    r->flags = PSTK_FLAG_CURSOR;
    r->capture16 = (uint16_t)c;
    uint64_t t = s ? c + 37 : c;
    r->cursor[0] =
            (float)(t >= 120 && t < 1100 ? 0.6 * sin((double)t * 2.0 * 3.14159265358979 / 180.0) : 0.0);
    r->cursor[1] = (float)(t >= 300 && t < 1000 ? ((t / 50) % 2 ? 0.4 : -0.4) : 0.0);
    static const struct {
        uint64_t at;
        unsigned kind, id;
        float value;
    } plan[] = {{40, PSTK_STATE, 0xd, 1},   {100, PSTK_STATE, 0xd, 0},  {200, PSTK_STATE, 0x71, 1},
                {230, PSTK_STATE, 0x71, 0}, {400, PSTK_STATE, 0xe, 1},  {430, PSTK_STATE, 0xe, 0},
                {500, PSTK_STATE, 0x70, 1}, {520, PSTK_STATE, 0x70, 0}, {600, PSTK_STATE, 2, 1},
                {640, PSTK_STATE, 2, 0},    {700, PSTK_RANGE, 1, 0.5f}, {760, PSTK_RANGE, 1, 0.0f},
                {800, PSTK_STATE, 0xd, 1},  {830, PSTK_STATE, 0xd, 0},  {900, PSTK_RANGE, 2, -0.3f},
                {960, PSTK_RANGE, 2, 0.0f}};
    for (unsigned i = 0; i < sizeof(plan) / sizeof(*plan); i++) {
        if (plan[i].at != t) {
            continue;
        }
        pstk_event *e = &r->events[r->count++];
        e->kind = (unsigned char)plan[i].kind;
        e->id = (uint16_t)plan[i].id;
        if (plan[i].kind == PSTK_RANGE) {
            memcpy(&e->value, &plan[i].value, 4);
        } else {
            e->value = plan[i].value != 0.0f;
        }
    }
}
static void topr_write_bank(unsigned s) {
    float rot[3] = {(float)topr.u[s][0], (float)topr.u[s][1], (float)topr.u[s][2]},
          throttle = (float)topr.u[s][3],
          linear[3] = {(float)topr.u[s][4], (float)topr.u[s][5], (float)topr.u[s][6]};
    unsigned char on = 1;
    if (!s) {
        memcpy(pnat_base + OPRED_BANK_ROT, rot, 12);
        memcpy(pnat_base + OPRED_BANK_THROTTLE, &throttle, 4);
        memcpy(pnat_base + OPRED_BANK_LINEAR, linear, 12);
        pnat_base[OPRED_BANK_FLIGHT] = on;
    } else {
        unsigned char *store = pslots[2].store;
        memcpy(store + test_pslot_store_offset(OPRED_BANK_ROT), rot, 12);
        memcpy(store + test_pslot_store_offset(OPRED_BANK_THROTTLE), &throttle, 4);
        memcpy(store + test_pslot_store_offset(OPRED_BANK_LINEAR), linear, 12);
        store[test_pslot_store_offset(OPRED_BANK_FLIGHT)] = on;
    }
}
/* Both banks of the published pose block hold the simulated pose; the words after the PosRot are markers. */
static void topr_write_block(unsigned s) {
    for (unsigned b = 0; b < 2; b++) {
        float *f = topr_block[s][b];
        for (unsigned i = 0; i < 3; i++) {
            f[i] = (float)topr.pose[s].p[i];
            for (unsigned j = 0; j < 3; j++) {
                f[4 * (i + 1) + j] = (float)topr.pose[s].r[3 * i + j];
            }
        }
        f[3] = 1.0f;
        f[7] = f[11] = f[15] = 0.0f;
        for (unsigned i = 16; i < 24; i++) {
            f[i] = 100.0f + (float)i + (float)s; /* scale, velocity: the engine's */
        }
    }
}
static void topr_view(unsigned char *ship, unsigned char *zone, float *b0, float *b1) {
    memcpy(ship + 0x70, &zone, 8);
    for (unsigned b = 0; b < 2; b++) {
        unsigned char *vc = ship + PREDICT_VIEW_CACHE + b * PREDICT_VIEW_STRIDE;
        float *block = b ? b1 : b0;
        memcpy(vc, &zone, 8);
        memcpy(vc + PREDICT_VIEW_BLOCK, &block, 8);
    }
}
/* One admitted tick as the engine runs it: arrivals, path_release (apply and consume), slot 3 (the
 * truth responds, publishes the bank and the pose block), slot 6 (capture, then the predictor). */
static void topr_tick(uint64_t T) {
    if (T > TOPR_ARRIVAL) { /* slot 2's record captured at T-2 arrives */
        uint64_t c = T - TOPR_ARRIVAL;
        pstk_staged *e = &pstk_ring[1][(c + TOPR_DELAY) % PSTK_RING];
        memset(e, 0, sizeof(*e));
        e->tick = c + TOPR_DELAY;
        e->length = topr.staged_length[1][c % PSTK_RING];
        memcpy(e->bytes, topr.staged[1][c % PSTK_RING], e->length);
        e->present = 1;
    }
    stats.issued = T;
    pstk_frame_tick = T;
    for (unsigned s = 0; s < 2; s++) {
        if (T > TOPR_DELAY) {
            pstk_staged *e = &pstk_ring[s][T % PSTK_RING];
            pstk_record r;
            assert(e->present && e->tick == T && pstk_decode(e->bytes, e->length, &r) &&
                   r.capture16 == (uint16_t)(T - TOPR_DELAY));
            topr_apply(&topr.k[s], &r);
            e->present = 0;
        }
        topr_commands(s);
        topr_respond(s);
        topr_write_bank(s);
        topr_write_block(s);
        if (!s && (topr.frozen || (topr.stale && !(T % 2)))) {
            memcpy(topr_block[0][0], topr.held[0], sizeof(topr.held[0]));
            memcpy(topr_block[0][1], topr.held[1], sizeof(topr.held[1]));
        } else if (!s) {
            memcpy(topr.held[0], topr_block[0][0], sizeof(topr.held[0]));
            memcpy(topr.held[1], topr_block[0][1], sizeof(topr.held[1]));
        }
    }
    for (unsigned s = 0; s < 2; s++) { /* capture at T */
        pstk_record r;
        unsigned char bytes[PSTK_BYTES_MAX];
        topr_script(s, T, &r);
        unsigned n = pstk_encode(&r, bytes);
        if (!s) {
            pstk_local *l = &pstk_locals[T % PSTK_RING];
            memset(l, 0, sizeof(*l));
            l->capture = T;
            l->apply = T + TOPR_DELAY;
            l->length = n;
            l->used = 1;
            memcpy(l->bytes, bytes, n);
            pstk_staged *e = &pstk_ring[0][(T + TOPR_DELAY) % PSTK_RING];
            memset(e, 0, sizeof(*e));
            e->tick = T + TOPR_DELAY;
            e->length = n;
            memcpy(e->bytes, bytes, n);
            e->present = 1;
        } else {
            memcpy(topr.staged[1][T % PSTK_RING], bytes, n);
            topr.staged_length[1][T % PSTK_RING] = n;
        }
    }
    /* The predictor only reads engine memory in slot 6: ships, pose blocks and the bank stay as they are. */
    static unsigned char ships[sizeof(topr_ship)], respawn[sizeof(topr_respawn)], blocks[sizeof(topr_block)],
            bank[0xe0];
    if (topr.check_writes) {
        memcpy(ships, topr_ship, sizeof(ships));
        memcpy(respawn, topr_respawn, sizeof(respawn));
        memcpy(blocks, topr_block, sizeof(blocks));
        memcpy(bank, pnat_base + OPRED_BANK_ROT, sizeof(bank));
    }
    const char *why;
    assert(opred_frame(T, &why));
    if (topr.check_writes) {
        assert(!memcmp(ships, topr_ship, sizeof(ships)) && !memcmp(respawn, topr_respawn, sizeof(respawn)) &&
               !memcmp(blocks, topr_block, sizeof(blocks)) &&
               !memcmp(bank, pnat_base + OPRED_BANK_ROT, sizeof(bank)));
    }
}
/* Along the ship's forward axis (row 3 of a 16-float block): how far a is ahead of b. */
static double topr_ahead(const float *a, const float *b, const float *block) {
    double d = 0;
    for (unsigned i = 0; i < 3; i++) {
        d += ((double)a[i] - (double)b[i]) * (double)block[12 + i];
    }
    return d;
}
/* Slot 10: the original reads what each ship's entry [0] points at. */
static void topr_render(void *self) {
    assert(self == (void *)&topr);
    ++topr.render_calls;
    for (unsigned s = 0; s < 2; s++) {
        float *at = NULL;
        memcpy(&at, topr_ship[s] + PREDICT_VIEW_CACHE + PREDICT_VIEW_BLOCK, 8);
        topr.render_seen[s] = at == opred_blocks[s];
        memcpy(topr.render_floats[s], at, sizeof(topr.render_floats[s]));
        topr.render_owned[s] = opred_owns(topr_ship[s]);
    }
    if (topr.render_overwrite) {
        float *f = topr_foreign;
        memcpy(topr_ship[0] + PREDICT_VIEW_CACHE + PREDICT_VIEW_BLOCK, &f, 8);
    }
    if (topr.render_throw) {
        RaiseException(0xe0525233, 0, 0, NULL);
    }
}
static int topr_slot10(void) {
    uint64_t word = 0x99;
    int caught = 0;
    __try {
        render_rng_execute(topr_render, &topr, &word, NULL);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        caught = 1;
    }
    assert(word == 0x99);
    return caught;
}
static double topr_display_error(
        unsigned s) { /* |shown - the pose the truth will have h ticks on| is checked by the module itself */
    const opred_slot *p = &opred_slots[s];
    return p->pos[PREDICT_DISPLAY].n ? opred_mean(&p->pos[PREDICT_DISPLAY]) : 0.0;
}
static void topr_setup(int mode, int others) {
    memset(&topr, 0, sizeof(topr));
    memset(topr_ship, 0, sizeof(topr_ship));
    memset(topr_respawn, 0, sizeof(topr_respawn));
    for (unsigned s = 0; s < 2; s++) {
        topr_view(topr_ship[s], topr_zone[0], topr_block[s][0], topr_block[s][1]);
        predict_pose start = {{1000.0 + 400.0 * s, -500.0, 20000.0}, {1, 0, 0, 0, 1, 0, 0, 0, 1}};
        topr.pose[s] = start;
        topr_write_block(s);
    }
    memset(pstk_ring, 0, sizeof(pstk_ring));
    memset(pstk_locals, 0, sizeof(pstk_locals));
    memset(pilot_slots, 0, sizeof(pilot_slots));
    for (unsigned s = 0; s < 2; s++) {
        pilot_slots[s].object = topr_ship[s];
        pilot_slots[s].resolved = 1;
        pilot_slots[s].saved = 0xa001 + s;
    }
    pilot_slot_count = 2;
    pilot_source = PILOT_SOURCE_WIRE;
    pilot_delay = TOPR_DELAY;
    pilot_armed = 1;
    pilot_start = 4;
    pilot_stop = 100000;
    pnat_armed = 1;
    pnat_mode = PNAT_MODE_STOCK;
    pstk_capturing = 1;
    pstk_capture_slot = 1;
    pstk_slot_mask = 3;
    pstk_frame_tick = 0;
    memset(&pslots[2], 0, sizeof(pslots[2]));
    pslots[2].seated = 1;
    pnat_base = image;
    *(unsigned *)(X4P(PREDICT_VIEW_INDEX)) = 0;
    stats.slot = 1;
    stats.active = 1;
    stats.issued = 0;
    memset(opred_slots, 0, sizeof(opred_slots));
    opred_armed = 0;
    const char *why;
    assert(opred_arm(mode, others, 150, 10, &why) && opred_horizon == TOPR_DELAY && opred_slots[0].own &&
           opred_slots[0].enabled);
    assert(opred_slots[1].enabled == (unsigned)others && !opred_slots[1].own);
}
static void topr_teardown(void) {
    memset(opred_slots, 0, sizeof(opred_slots));
    opred_armed = 0;
    opred_mode = OPRED_OFF;
    opred_others = 0;
    opred_cap = opred_tau_ms = opred_horizon = 0;
    opred_frames = opred_last_tick = 0;
    opred_failures = 0;
    opred_stage = "off";
    opred_open = 0;
    opred_display_offset = NULL;
    opred_present_calls = opred_present_applied = opred_present_restored = opred_present_lost =
            opred_present_refused = 0;
    opred_present_stale = opred_present_previous = opred_present_thread = 0;
    memset(pilot_slots, 0, sizeof(pilot_slots));
    pilot_slot_count = pilot_source = pilot_delay = 0;
    pilot_armed = 0;
    pilot_start = pilot_stop = 0;
    pnat_armed = 0;
    pnat_mode = 0;
    pstk_capturing = 0;
    pstk_capture_slot = 0;
    pstk_slot_mask = 0;
    pstk_frame_tick = 0;
    memset(pstk_ring, 0, sizeof(pstk_ring));
    memset(pstk_locals, 0, sizeof(pstk_locals));
    memset(&pslots[2], 0, sizeof(pslots[2]));
}
static void test_opred_features(void) {
    /* Store offsets: the slots' own walk. */
    static const unsigned addresses[] = {OPRED_BANK_ROT, OPRED_BANK_THROTTLE, OPRED_BANK_LINEAR,
                                         OPRED_BANK_FLIGHT};
    for (unsigned i = 0; i < 4; i++) {
        assert(opred_store_offset(addresses[i], 1) == (int)test_pslot_store_offset(addresses[i]));
    }
    assert(opred_store_offset(0x1000, 4) == -1 &&
           opred_store_offset(0x2f4b76c, 8) == -1); /* not a region / crosses its end */
    /* Fold: ranges and states held, the wheel an impulse, the cursor per record, actions and SPACE counted. */
    opred_held h;
    memset(&h, 0, sizeof(h));
    pstk_record r;
    memset(&r, 0, sizeof(r));
    uint64_t actions = 0, edges = 0;
    double phi[OPRED_FEATURES];
    float half = 0.5f, wheel = 2.0f;
    r.flags = PSTK_FLAG_CURSOR;
    r.cursor[0] = 0.25f;
    r.cursor[2] = -1.0f;
    r.count = 5;
    r.events[0] = (pstk_event){PSTK_RANGE, 2, 0};
    memcpy(&r.events[0].value, &half, 4);
    r.events[1] = (pstk_event){PSTK_STATE, 0x71, 1};
    r.events[2] = (pstk_event){PSTK_RANGE, 0xa, 0};
    memcpy(&r.events[2].value, &wheel, 4);
    r.events[3] = (pstk_event){PSTK_ACTION, 0x7b, 0};
    r.events[4] = (pstk_event){PSTK_SPACE, 8, 1};
    opred_fold(&h, &r, &actions, &edges);
    opred_features(&h, phi);
    int pitch = opred_index(pstk_replay_ranges, OPRED_RANGES, 2),
        wheel_at = opred_index(pstk_replay_ranges, OPRED_RANGES, 0xa),
        roll = opred_index(pstk_replay_states, OPRED_STATES, 0x71);
    assert(pitch >= 0 && wheel_at >= 0 && roll >= 0 && actions == 1 && edges == 1);
    assert(phi[0] == 0.25 && phi[1] == 0 && phi[2] == -1.0 && phi[OPRED_CURSOR + pitch] == 0.5 &&
           phi[OPRED_CURSOR + wheel_at] == 2.0 && phi[OPRED_CURSOR + OPRED_RANGES + roll] == 1.0);
    memset(&r, 0, sizeof(r));
    opred_fold(&h, &r, NULL, NULL);
    opred_features(&h, phi); /* the next record: no events, no cursor */
    assert(phi[0] == 0 && phi[2] == 0 && phi[OPRED_CURSOR + pitch] == 0.5 &&
           phi[OPRED_CURSOR + wheel_at] == 0 && phi[OPRED_CURSOR + OPRED_RANGES + roll] == 1.0);
    float nan = NAN;
    r.count = 1;
    r.events[0] = (pstk_event){PSTK_RANGE, 2, 0};
    memcpy(&r.events[0].value, &nan, 4);
    opred_fold(&h, &r, NULL, NULL);
    assert(h.range[pitch] == 0.5f); /* a non-finite value is not taken */
    /* Records: the applied one stays readable once consumed; a pending own one comes from the capture ring. */
    memset(pstk_ring, 0, sizeof(pstk_ring));
    memset(pstk_locals, 0, sizeof(pstk_locals));
    pilot_delay = 3;
    pstk_record w, got;
    topr_script(0, 40, &w);
    unsigned char bytes[PSTK_BYTES_MAX];
    unsigned n = pstk_encode(&w, bytes);
    pstk_staged *e = &pstk_ring[0][43 % PSTK_RING];
    e->tick = 43;
    e->length = n;
    memcpy(e->bytes, bytes, n);
    e->present = 0;
    assert(opred_record_applied(1, 43, &got) && got.count == 1 && !opred_record_applied(1, 44, &got) &&
           !opred_record_pending(1, 0, 43, &got));
    e->present = 1;
    assert(opred_record_pending(1, 0, 43, &got) && !opred_record_pending(2, 0, 43, &got));
    pstk_local *l = &pstk_locals[40 % PSTK_RING];
    l->capture = 40;
    l->apply = 43;
    l->used = 1;
    l->length = n;
    memcpy(l->bytes, bytes, n);
    assert(opred_record_pending(1, 1, 43, &got) && !opred_record_pending(1, 1, 44, &got));
    l->apply = 44;
    assert(!opred_record_pending(1, 1, 43, &got));
    memset(pstk_ring, 0, sizeof(pstk_ring));
    memset(pstk_locals, 0, sizeof(pstk_locals));
    pilot_delay = 0;
}
static void test_opred_models(void) {
    /* Command model: a static map, a lag and an integrator; ready only when better than holding. */
    opred_command m;
    opred_command_reset(&m);
    double u[OPRED_CHANNELS] = {0}, prev[OPRED_CHANNELS], phi[OPRED_FEATURES], next[OPRED_CHANNELS];
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        assert(!opred_command_ready(&m, c));
    }
    uint32_t seed = 7;
    for (unsigned t = 0; t < 3000; t++) {
        memset(phi, 0, sizeof(phi));
        seed = seed * 1664525u + 1013904223u;
        phi[0] = sin(t * 0.07);
        phi[OPRED_CURSOR] = (seed >> 28) & 1 ? 0.5 : 0.0;
        phi[OPRED_CURSOR + OPRED_RANGES] = (t / 40) % 3 == 1;
        phi[OPRED_CURSOR + OPRED_RANGES + 1] = (t / 40) % 3 == 2;
        memcpy(prev, u, sizeof(prev));
        u[0] = phi[0] + phi[OPRED_CURSOR];
        u[1] = 0.8 * u[1] + 0.2 * phi[OPRED_CURSOR + OPRED_RANGES];
        u[3] = topr_clamp(
                u[3] + 0.02 * (phi[OPRED_CURSOR + OPRED_RANGES] - phi[OPRED_CURSOR + OPRED_RANGES + 1]), -5,
                5);
        opred_command_learn(&m, prev, phi, u);
    }
    assert(opred_command_ready(&m, 0) && opred_command_ready(&m, 1) && opred_command_ready(&m, 3) &&
           !opred_command_ready(&m, 2));
    memset(phi, 0, sizeof(phi));
    phi[0] = 0.3;
    phi[OPRED_CURSOR] = 0.5;
    phi[OPRED_CURSOR + OPRED_RANGES] = 1;
    double from[OPRED_CHANNELS] = {0.1, 0.4, 7, 0.5, 0, 0, 0};
    opred_command_step(&m, from, phi, next);
    assert(fabs(next[0] - 0.8) < 1e-3 && fabs(next[1] - 0.52) < 1e-3 && next[2] == 7 &&
           fabs(next[3] - 0.52) < 1e-3);
    /* Response model: a first-order response is fitted; holding wins on an axis it cannot explain. */
    opred_axis a;
    opred_axis_reset(&a);
    double v = 0, uu[OPRED_CHANNELS] = {0}, up[OPRED_CHANNELS] = {0};
    for (unsigned t = 0; t < 2000; t++) {
        memcpy(up, uu, sizeof(up));
        uu[0] = (t / 60) % 2 ? 1.0 : -0.5;
        double before = v;
        v += 0.3 * (2.0 * uu[0] - v);
        opred_axis_learn(&a, 3, before, up, uu, v);
    }
    assert(opred_axis_ready(&a) && a.refused <= 5 && a.saturated > 0 && fabs(a.w[0] - 0.7) < 1e-4 &&
           fabs(a.w[1] - 0.6) < 1e-4 && a.envelope[0] > 0.4 && a.envelope[1] > 0.4);
    const opred_axis fitted = a;
    double vs[OPRED_AXES] = {0, 0, 0, 0.5, 0, 0};
    uu[0] = 1.0;
    opred_axis axes[OPRED_AXES];
    for (unsigned i = 0; i < OPRED_AXES; i++) {
        opred_axis_reset(&axes[i]);
    }
    axes[3] = a;
    opred_axes_step(axes, 1, vs, uu, NULL);
    assert(fabs(vs[3] - (0.7 * 0.5 + 0.6)) < 1e-4);
    vs[3] = 0.5;
    opred_axes_step(axes, 0, vs, uu, NULL);
    assert(vs[3] == 0.5); /* flight control off: constant velocity */
    /* An impulse is refused once the model is in use; its fit stays. */
    double w0 = a.w[0];
    uint64_t refused = a.refused;
    opred_axis_learn(&a, 3, 1.0, uu, uu, 9.0);
    assert(a.refused == refused + 1 && a.w[0] == w0);
    double envelope = a.envelope[0];
    assert(envelope < 1.0);
    opred_axis_learn(&a, 3, 1.0, uu, uu, 1.75);
    assert(a.refused == refused + 2 && a.w[0] == w0); /* most of the change unexplained */
    up[0] = -0.5;
    opred_axis_learn(&a, 3, 1.0, up, uu, 1.6);
    assert(a.refused == refused + 2 && a.w[0] != w0); /* the controls changed: fitted */
    up[0] = -0.5;
    opred_axis_learn(&a, 3, 1.0, up, uu, 40.0);
    assert(a.envelope[0] <= 1.5 * envelope + 1e-12); /* an impulse does not open the envelope */
    /* The envelope bounds a predicted change. */
    a = fitted;
    a.envelope[0] = a.envelope[1] = 0.01;
    axes[3] = a;
    vs[3] = 0;
    uu[0] = 1.0;
    opred_axes_step(axes, 1, vs, uu, NULL);
    assert(fabs(vs[3] - 0.01) < 1e-12);
    /* Noise only: the model is never ready (no better than constant velocity). */
    opred_axis_reset(&a);
    seed = 3;
    for (unsigned t = 0; t < 2000; t++) {
        seed = seed * 1664525u + 1013904223u;
        double noisy = ((seed >> 8) & 0xffff) / 65536.0 - 0.5;
        opred_axis_learn(&a, 0, 0, uu, uu, noisy);
    }
    assert(!opred_axis_ready(&a));
    /* RLS: a degenerate update leaves P alone. */
    double P[4] = {1, 0, 0, 1}, x[2] = {NAN, 0}, k[2];
    assert(!opred_rls_gain(P, 2, x, k) && P[0] == 1);
    /* Smoothing: decay, then a snap beyond the bounds. */
    predict_offset c;
    memset(&c, 0, sizeof(c));
    predict_pose p0 = {{0, 0, 0}, {1, 0, 0, 0, 1, 0, 0, 0, 1}}, p1 = p0;
    p1.p[0] = 4;
    double lambda = exp(-1000.0 * PREDICT_DT / 150.0);
    assert(!opred_smooth(&c, &p1, &p0, lambda, 20, 0, 0) && fabs(c.p[0] - 4 * lambda) < 1e-12);
    for (unsigned i = 0; i < 10; i++) {
        assert(!opred_smooth(&c, &p0, &p0, lambda, 20, 0, 0));
    }
    assert(fabs(c.p[0] - 4 * pow(lambda, 11)) < 1e-12);
    p1.p[0] = 25;
    assert(opred_smooth(&c, &p1, &p0, lambda, 20, 0, 0) && c.p[0] == 0);
    p1.p[0] = 25;
    assert(!opred_smooth(&c, &p1, &p0, lambda, 40, 0, 0));
    memset(&c, 0, sizeof(c));
    p1.p[0] = 0;
    predict_exp((const double[3]){0, 0.5, 0}, p1.r);
    assert(opred_smooth(&c, &p1, &p0, 1.0, 20, 0, 0));
    /* The band: a jump inside it is shown at once, only the excess is smoothed. */
    memset(&c, 0, sizeof(c));
    p1 = p0;
    p1.p[1] = 0.15;
    assert(!opred_smooth(&c, &p1, &p0, lambda, 20, 0.2, 0) && c.p[1] == 0);
    p1.p[1] = 0.5;
    assert(!opred_smooth(&c, &p1, &p0, lambda, 20, 0.2, 0) && fabs(c.p[1] - 0.3 * lambda) < 1e-12);
    memset(&c, 0, sizeof(c));
    p1 = p0;
    predict_exp((const double[3]){0.002, 0, 0}, p1.r);
    assert(!opred_smooth(&c, &p1, &p0, lambda, 20, 0, 0.003) && c.r[0] == 0);
}
/* Observe on fake engine memory: both slots, then the correction policy and the reset causes. */
/* The rate model on X4's measured shape of an angular axis (1 Dec, 9-tick delay rows): the rate steered to G u, reached at
 * an acceleration limit with a soft start and end. It learns G on held controls, then the step; over a 9-tick horizon it
 * beats the axis model and constant velocity, and the choice (opred_rate_use) follows the h-step scores. */
static double topr_rate_truth(double v, double *a, double u) {
    const double target = 0.87 * u, want = topr_clamp(0.35 * (target - v), -0.05, 0.05);
    *a += topr_clamp(want - *a, -0.018, 0.018);
    return v + *a;
}
static void test_opred_rate(void) {
    opred_rate r;
    opred_rate_reset(&r);
    opred_axis ax;
    opred_axis_reset(&ax);
    double v[3] = {0, 0, 0}, u[3][OPRED_CHANNELS], acc = 0, err[3] = {0, 0, 0};
    unsigned n = 0;
    memset(u, 0, sizeof(u));
    static const double plan[] = {0.5, 0, -1.0, 0, 0.25, 0, 1.0, 0, -0.6, 0};
    for (unsigned t = 0; t < 6000; t++) {
        const double cmd = plan[(t / 45) % 10];
        memcpy(u[0], u[1], sizeof(u[0]));
        memcpy(u[1], u[2], sizeof(u[0]));
        u[2][0] = cmd;
        v[0] = v[1];
        v[1] = v[2];
        v[2] = topr_rate_truth(v[1], &acc, cmd);
        if (t >= 2) {
            opred_rate_learn(&r, 4, v[0], v[1], v[2], u[0], u[1], u[2]);
            opred_axis_learn(&ax, 4, v[1], u[1], u[2], v[2]);
        }
        if (t < 3000 || !opred_rate_ready(&r) || !opred_axis_ready(&ax)) {
            continue;
        }
        /* 9 ticks ahead with the controls of the next 9 ticks known (the own pending records) */
        double vr = v[2], dv = v[2] - v[1], va = v[2], vt = v[2], at = acc, dr = 0, da = 0, dd = 0, dt = 0;
        for (unsigned k = 1; k <= 9; k++) {
            const double c = plan[((t + k) / 45) % 10];
            double uk[OPRED_CHANNELS] = {0};
            uk[0] = c;
            vr = opred_rate_step(&r, vr, &dv, uk);
            va = opred_axis_predict(&ax, va, uk);
            vt = topr_rate_truth(vt, &at, c);
            dr += vr;
            da += va;
            dd += v[2];
            dt += vt;
        }
        err[0] += (da - dt) * (da - dt);
        err[1] += (dr - dt) * (dr - dt);
        err[2] += (dd - dt) * (dd - dt);
        ++n;
    }
    printf("own predict rate model: G=%.4g/%.4g w=%.3g/%.3g steady=%llu fitted=%llu rms 9-step rate %.4g axis %.4g dead %.4g\n",
           r.G[0], r.G[OPRED_CHANNELS], r.w[0], r.w[1], (unsigned long long)r.steady,
           (unsigned long long)r.fitted, sqrt(err[1] / n), sqrt(err[0] / n), sqrt(err[2] / n));
    assert(opred_rate_ready(&r) && fabs(r.G[0] - 0.87) < 0.01 && fabs(r.G[OPRED_CHANNELS]) < 0.01 &&
           n > 2000);
    assert(err[1] * 4 < err[0] && err[1] * 10 < err[2]);
    /* The step stays inside the envelope. */
    double d = 0;
    const double big[OPRED_CHANNELS] = {50.0, 0, 0, 0, 0, 0, 0}, next = opred_rate_step(&r, 0, &d, big);
    assert(next > 0 && next <= r.envelope[0] + 1e-12 && d == next);
    /* The choice: drawn only once scored better than both the axis model and constant velocity. */
    r.checks = OPRED_READY;
    r.err[0] = 1.0;
    r.err[1] = 0.5;
    r.err[2] = 2.0;
    assert(opred_rate_use(&r));
    r.err[1] = 1.5;
    assert(!opred_rate_use(&r));
    r.err[1] = 0.5;
    r.err[2] = 0.5;
    assert(!opred_rate_use(&r));
    r.err[2] = 2.0;
    r.checks = OPRED_READY - 1;
    assert(!opred_rate_use(&r));
    /* Noise without held controls: G is never fitted, never ready. */
    opred_rate_reset(&r);
    unsigned seed = 5;
    double z[OPRED_CHANNELS] = {0}, w2[3] = {0, 0, 0};
    for (unsigned t = 0; t < 3000; t++) {
        seed = seed * 1664525u + 1013904223u;
        w2[0] = w2[1];
        w2[1] = w2[2];
        w2[2] = (((seed >> 8) & 0xffff) / 65536.0 - 0.5) * 0.2;
        z[0] = (t % 2) ? 0.3 : -0.3;
        double z1[OPRED_CHANNELS] = {0}, z2[OPRED_CHANNELS] = {0};
        z1[0] = -z[0];
        z2[0] = z[0];
        opred_rate_learn(&r, 4, w2[0], w2[1], w2[2], z2, z1, z);
    }
    assert(!opred_rate_ready(&r) && r.steady == 0);
}
/* own_solver's place (opred_solver_path) in test_opred_observe: counts the calls, checks that the pose it is
 * asked from is a rotation (predict_pose_from_bank's tolerance), draws nothing (the models' path stays). */
static int topr_solver(uint64_t tick, unsigned steps, const double u_now[OPRED_CHANNELS],
                       const double (*u)[OPRED_CHANNELS], const predict_pose *at,
                       const double rates[OPRED_AXES], int again, predict_pose *path) {
    (void)tick, (void)steps, (void)u_now, (void)u, (void)rates, (void)again, (void)path;
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            const double *a = at->r + 3 * i, *b = at->r + 3 * j;
            assert(fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] - (i == j ? 1.0 : 0.0)) <= 2e-3);
        }
    }
    ++topr.solver_calls;
    return 0;
}
/* Re-read the active image on each access. The fixtures can replace it between scenarios. */
static unsigned *topr_view_index(void) {
    return (unsigned *)X4P(PREDICT_VIEW_INDEX);
}
static unsigned char *topr_input_bank(void) {
    return X4P(X4_RVA_PLAYER_CONTROLLER_INPUT_ROTATION);
}

static void test_opred_observe(void) {
    unsigned saved_view = *topr_view_index(), saved_slot = stats.slot;
    uint64_t saved_issued = stats.issued;
    int saved_active = stats.active;
    unsigned char saved_bank[0xe0];
    memcpy(saved_bank, topr_input_bank(), sizeof(saved_bank));
    unsigned char *saved_pnat = pnat_base;
    topr_setup(OPRED_OBSERVE, 1);
    topr.check_writes = 1; /* observe never writes engine memory (checked around every frame) */
    for (uint64_t T = 1; T <= 1200; T++) {
        topr_tick(T);
    }
    const opred_slot *own = &opred_slots[0], *other = &opred_slots[1];
    printf("own predict slot1 angle model %.4g dead %.4g model %.4g/%.4g dead %.4g/%.4g none %.4g display %.4g lead %.4g/%.4g ready=%04x checked=%llu missing=%llu\n",
           opred_mean(&own->ang[PREDICT_MODEL]), opred_mean(&own->ang[PREDICT_DEAD]),
           opred_mean(&own->pos[PREDICT_MODEL]), own->pos[PREDICT_MODEL].max,
           opred_mean(&own->pos[PREDICT_DEAD]), own->pos[PREDICT_DEAD].max,
           opred_mean(&own->pos[PREDICT_NONE]), topr_display_error(0), opred_mean(&own->lead_pos),
           own->lead_pos.max, opred_ready_mask(own), (unsigned long long)own->checked,
           (unsigned long long)own->missing);
    printf("own predict slot2 model %.4g/%.4g dead %.4g/%.4g none %.4g display %.4g angle model %.4g dead %.4g ready=%04x missing=%llu\n",
           opred_mean(&other->pos[PREDICT_MODEL]), other->pos[PREDICT_MODEL].max,
           opred_mean(&other->pos[PREDICT_DEAD]), other->pos[PREDICT_DEAD].max,
           opred_mean(&other->pos[PREDICT_NONE]), topr_display_error(1),
           opred_mean(&other->ang[PREDICT_MODEL]), opred_mean(&other->ang[PREDICT_DEAD]),
           opred_ready_mask(other), (unsigned long long)other->missing);
    fflush(stdout);
    /* The own ship: every pending record known, the model well ahead of dead reckoning and of no prediction. */
    assert(own->checked >= 1190 && own->missing <= 2 && own->samples == 1200 &&
           !own->snaps); /* two records before the first capture */
    for (unsigned r = 0; r < OPRED_RESETS; r++) {
        assert(!own->resets[r]);
    }
    assert(opred_mean(&own->pos[PREDICT_MODEL]) * 4 < opred_mean(&own->pos[PREDICT_DEAD]));
    assert(opred_mean(&own->ang[PREDICT_MODEL]) * 2.5 < opred_mean(&own->ang[PREDICT_DEAD]));
    assert(own->pos[PREDICT_NONE].max > 0.8 * 300.0 * TOPR_DELAY * PREDICT_DT &&
           own->pos[PREDICT_MODEL].max < 1.0 && own->ang[PREDICT_MODEL].max < 0.02);
    assert(own->pos[PREDICT_DISPLAY].n > 1000 && topr_display_error(0) < opred_mean(&own->pos[PREDICT_DEAD]));
    assert((opred_ready_mask(own) & 0x0b) == 0x0b && (opred_ready_mask(own) & (1u << (8 + 2))) &&
           (opred_ready_mask(own) & (1u << (8 + 4))));
    assert(fabs(own->h_eff - 3.0) < 1e-12 && own->lead_pos.max < 40.0);
    /* The other ship: two of three records missing every tick, still better than dead reckoning. */
    assert(other->missing >= 2 * 1100 && other->checked >= 1190);
    assert(opred_mean(&other->pos[PREDICT_MODEL]) < opred_mean(&other->pos[PREDICT_DEAD]));
    assert(opred_mean(&other->ang[PREDICT_MODEL]) < opred_mean(&other->ang[PREDICT_DEAD]));
    char text[8192];
    assert(opred_row(text, sizeof(text)) && !strncmp(text, "tick=1200 h=3 s1=3/", 19) &&
           strstr(text, " s2=3/"));
    { /* the own slot's raw part: 7 channels; 6 rates; 6 lead; flight on; 7 ranges; states; cursor; autopilot; sample */
        const char *raw = strstr(text, " raw=");
        unsigned groups = 0, commas = 0;
        assert(raw && !strstr(raw + 1, " raw="));
        for (const char *c = raw + 1; *c && *c != ' '; c++) {
            if (*c == ';') {
                ++groups;
            }
            if (*c == ',') {
                ++commas;
            }
        }
        assert(groups == 8 && commas == 6 + 5 + 5 + 6 + 2);
    }
    assert(opred_status(text, sizeof(text)) &&
           strstr(text, "mode=observe armed=1 horizon=3 cap=10 delay=3 tau_ms=150 others=1") &&
           strstr(text, " s1: own=1 samples=1200") &&
           strstr(text, "resets=read:0,parent:0,jump:0,ship:0,dead:0") && strstr(text, " lead="));
    /* A ram: a lateral kick the controls did not cause. Not fitted, no snap; the shown pose converges. */
    uint64_t refused = own->axis[0].refused, snaps = own->snaps;
    topr.kick[0][0] = 1.5 / (TOPR_DELAY * PREDICT_DT);
    topr_tick(1201); /* the path moves 1.5 m */
    double first = sqrt(predict_dot3(own->correction.p, own->correction.p));
    topr_tick(1202);
    topr_tick(1203);
    double later = sqrt(predict_dot3(own->correction.p, own->correction.p));
    assert(own->axis[0].refused == refused + 1 && own->snaps == snaps && first > 0.3 && later < first);
    for (uint64_t T = 1204; T < 1240; T++) {
        topr_tick(T);
    }
    assert(sqrt(predict_dot3(own->correction.p, own->correction.p)) < 0.05 * first);
    /* An explosion: a jump of the path beyond 20 m plus a step's motion snaps (counted), the ship is not reset. */
    topr.kick[0][1] = 50.0 / (TOPR_DELAY * PREDICT_DT);
    topr_tick(1240); /* the path moves 50 m */
    assert(own->snaps == snaps + 1 && !own->resets[OPRED_RESET_JUMP]);
    for (uint64_t T = 1241; T < 1250; T++) {
        topr_tick(T);
    }
    assert(own->snaps == snaps + 1); /* the drift is predicted from then on */
    topr.kick[0][1] = -topr.v[0][1];
    for (uint64_t T = 1250; T < 1260; T++) {
        topr_tick(T);
    }
    /* Travel drive (3 Dec): the lead stays on at travel speed. Its position part is capped at OPRED_LEAD_POSITION while the
     * camera zone's large objects are not known to be clear (no render display sample: unknown), free with a sample of this
     * zone that holds none near, capped again (down by half a step of motion per step) with a station within its reach. */
    rdisp_items_valid = 0;
    rdisp_zone = NULL;
    topr.push[0] = 80.0;
    uint64_t T = 1260;
    while (sqrt(predict_dot3(topr.v[0], topr.v[0])) < 7000.0 && T < 1500) {
        topr_tick(T++);
    }
    topr.push[0] = 3.0;
    for (unsigned i = 0; i < 10; i++) {
        topr_tick(T++); /* about 7 km/s: a 3-step lead of ~350 m at the rig's 60 Hz */
    }
    assert(!own->suspends && !own->suspended && own->h_eff == 3.0 && !own->resets[OPRED_RESET_JUMP]);
    const uint64_t capped0 = own->capped;
    topr_tick(T++);
    assert(own->capped == capped0 + 1 && fabs(own->cap - OPRED_LEAD_POSITION) < 1e-9 && own->clear[0] > 0);
    assert(own->lead_now_pos < OPRED_LEAD_POSITION + 1.0); /* shown: the cap, the turn untouched */
    rdisp_items_valid = 1;
    rdisp_items_partial = 0;
    rdisp_zone = own->parent;
    rdisp_item_count[rdisp_gen] = 0;
    for (unsigned i = 0; i < 10; i++) {
        topr_tick(T++);
    }
    const uint64_t capped1 = own->capped;
    topr_tick(T++);
    assert(own->capped == capped1 && own->clear[2] >= 11 &&
           own->lead_now_pos > 330.0); /* free: the whole lead */
    uintptr_t station = (uintptr_t)X4P(0x2b764d8u);
    rdisp_item *it = &rdisp_items[rdisp_gen][0];
    memset(it, 0, sizeof(*it));
    it->object = (unsigned char *)&station;
    it->parent = rdisp_zone;
    for (unsigned k = 0; k < 3; k++) {
        it->pose[k] = (float)own->sim.p[k];
    }
    it->pose[0] += 8000.0f; /* the zone's own child */
    rdisp_item_count[rdisp_gen] = 1;
    /* Another zone's child at that place (stage 3 wide samples those too): other coordinates, no obstacle here. */
    it->parent = (unsigned char *)&station;
    {
        const uint64_t free0 = (uint64_t)own->clear[2];
        topr_tick(T++);
        assert(!own->clear[1] && (uint64_t)own->clear[2] == free0 + 1 && own->capped == capped1);
    }
    it->parent = rdisp_zone;
    const double before = own->cap;
    topr_tick(T++);
    assert(own->clear[1] == 1 && own->cap < before &&
           before - own->cap < 0.5 * 7200.0 * PREDICT_DT + 1.0); /* comes down by half a step at most */
    for (unsigned i = 0; i < 10; i++) {
        topr_tick(T++);
    }
    /* back at the cap; the drawn lead above it only by what is left of the correction (the cap's jump decays over tau) */
    assert(fabs(own->cap - OPRED_LEAD_POSITION) < 1e-9 && own->h_eff == 3.0 &&
           own->lead_now_pos <
                   OPRED_LEAD_POSITION + sqrt(predict_dot3(own->correction.p, own->correction.p)) + 1.0);
    rdisp_items_valid = 0;
    rdisp_item_count[rdisp_gen] = 0;
    rdisp_zone = NULL;
    /* Trust: the speed drops by 3 km/s for one step and comes back, which no model foresees (as the travel drive's stop and
     * engage): the prediction made in the slow step comes due 150 m short (over 50 m plus 15 % of the 350 m lead), the
     * lead waits 2h steps and ramps down; then it comes back. Forward, not sideways: above 8 km/s the lead is suspended. */
    const uint64_t distrusts0 = own->distrusts;
    topr.kick[0][2] = -3000.0;
    topr_tick(T++);
    topr.kick[0][2] = 3000.0;
    for (unsigned i = 0; i < 5; i++) {
        topr_tick(T++);
    }
    assert(own->distrusts == distrusts0 + 1 && own->h_eff < 3.0 && !own->resets[OPRED_RESET_JUMP]);
    for (unsigned i = 0; i < 24; i++) {
        topr_tick(T++);
    }
    assert(own->h_eff == 3.0 && own->distrusts == distrusts0 + 1);
    printf("own predict travel: lead kept at 7 km/s, capped %llu steps, clearance unknown/near/clear %llu/%llu/%llu PASS\n",
           (unsigned long long)own->capped, (unsigned long long)own->clear[0],
           (unsigned long long)own->clear[1], (unsigned long long)own->clear[2]);
    /* Superhighway speed: the lead ramps down by half a step per step, and back below the resume speed. */
    topr.push[0] = 80.0;
    while (opred_slots[0].h_eff > 0 && T < 1800) {
        double h = own->h_eff;
        topr_tick(T++);
        assert(own->h_eff == h || fabs(h - own->h_eff - OPRED_RAMP) < 1e-12 || own->h_eff == 0);
    }
    assert(own->suspends == 1 && own->suspended && own->h_eff == 0 && !own->resets[OPRED_RESET_JUMP]);
    topr_tick(T++);
    assert(fabs(own->lead_now_pos - sqrt(predict_dot3(own->correction.p, own->correction.p))) <
           1e-3); /* shown = S(T) plus what is left of C */
    topr.push[0] = -60.0;
    while (sqrt(predict_dot3(topr.v[0], topr.v[0])) > 200.0 && T < 2100) {
        topr_tick(T++);
    }
    topr.push[0] = 0;
    for (unsigned i = 0; i < 8; i++) {
        topr_tick(T++);
    }
    assert(!own->suspended && own->h_eff == 3.0);
    /* Reset causes: a teleport, a parent change (docking, a zone change), an unreadable pose, a new ship, a dead slot. */
    topr.pose[0].p[0] += 5000.0;
    topr_tick(T++);
    assert(own->resets[OPRED_RESET_JUMP] == 1 && own->h_eff == 0 && !own->have_end);
    for (unsigned i = 0; i < 6; i++) {
        topr_tick(T++);
    }
    assert(own->h_eff == 3.0 && own->resets[OPRED_RESET_JUMP] == 1);
    opred_zones_rule = 0; /* as before 6 Dec; test_opred_zones has the rest */
    topr_view(topr_ship[0], topr_zone[1], topr_block[0][0], topr_block[0][1]);
    topr_tick(T++);
    assert(own->resets[OPRED_RESET_PARENT] == 1);
    opred_zones_rule = 1;
    void *none = NULL;
    memcpy(topr_ship[0] + PREDICT_VIEW_CACHE + PREDICT_VIEW_BLOCK, &none, 8);
    topr_tick(T++);
    assert(own->resets[OPRED_RESET_READ] == 1 && !own->ready);
    topr_view(topr_ship[0], topr_zone[1], topr_block[0][0], topr_block[0][1]);
    topr_tick(T++);
    assert(own->ready && own->resets[OPRED_RESET_PARENT] == 1);
    /* A published pose that is no rotation (row z stretched: predict_pose_from_bank refuses it) resets the
     * predictor and never reaches own_solver's path: osolv_free_path gives NaNs on such a pose (FOUND-BUGS);
     * a pose the solver is asked from is one from_bank accepted or one advanced from such (step.h). */
    int (*const saved_solver)(uint64_t, unsigned, const double *, const double (*)[OPRED_CHANNELS],
                              const predict_pose *, const double *, int, predict_pose *) = opred_solver_path;
    opred_solver_path = topr_solver;
    topr.solver_calls = 0;
    for (unsigned i = 0; i < 4; i++) {
        topr_tick(T++);
    }
    const unsigned asked = topr.solver_calls;
    const uint64_t unreadable = own->resets[OPRED_RESET_READ];
    assert(asked > 0);
    topr.frozen = 1; /* the block keeps topr.held: the last floats, row z stretched in both banks */
    for (unsigned b = 0; b < 2; b++) {
        for (unsigned j = 0; j < 3; j++) {
            topr.held[b][12 + j] *= 1e24f;
        }
    }
    topr_tick(T++);
    assert(own->resets[OPRED_RESET_READ] == unreadable + 1 && !own->ready && topr.solver_calls == asked);
    topr.frozen = 0;
    for (unsigned i = 0; i < 4; i++) {
        topr_tick(T++);
    }
    assert(own->ready);
    opred_solver_path = saved_solver;
    topr_view(topr_respawn, topr_zone[1], topr_block[0][0], topr_block[0][1]);
    pilot_slots[0].object = topr_respawn;
    topr_tick(T++);
    assert(own->resets[OPRED_RESET_SHIP] == 1 && own->object == topr_respawn);
    pilot_slots[0].dead = 1;
    pilot_slots[0].object = NULL;
    pilot_slots[0].resolved = 0;
    topr_tick(T++);
    topr_tick(T++);
    assert(own->resets[OPRED_RESET_DEAD] == 1 && !own->ready && !own->object);
    assert(opred_row(text, sizeof(text)) && strstr(text, " s1=-"));
    /* Ticks only advance; a frame outside its tick is refused (never a stop). */
    const char *why;
    assert(!opred_frame(T - 1, &why) && !strcmp(why, "tick"));
    pstk_frame_tick = T + 5;
    assert(!opred_frame(T, &why) && !strcmp(why, "tick"));
    assert(opred_check_live()); /* observe never stops the gate */
    topr_teardown();
    pnat_base = saved_pnat;
    memcpy(topr_input_bank(), saved_bank, sizeof(saved_bank));
    *topr_view_index() = saved_view;
    stats.slot = saved_slot;
    stats.issued = saved_issued;
    stats.active = saved_active;
}
/* Present: the slot-10 pointer swap through the render RNG split's real wrapper. */
static double topr_offset_value;
static double topr_offset(void) {
    return topr_offset_value;
}
/* A superhighway (1 Dec, the user's 0.24 test: 'riding the highway looks choppy'): the own ship at a steady 10.7 km/s
 * (357 m a step at 30 Hz) whose pose block holds the previous step's pose on every other step. Before: a jump reset on every tick
 * the test could run, and every other step drawn without motion. Now: the stale samples are continued, no reset, the drawn
 * ship advances by one step's motion every step; steady acceleration at that speed resets nothing; a teleport still does. */
static void test_opred_highway(void) {
    unsigned saved_view = *topr_view_index(), saved_slot = stats.slot;
    uint64_t saved_issued = stats.issued;
    int saved_active = stats.active;
    unsigned char saved_bank[0xe0];
    memcpy(saved_bank, topr_input_bank(), sizeof(saved_bank));
    unsigned char *saved_pnat = pnat_base;
    topr_setup(OPRED_OBSERVE, 0);
    uint64_t T = 1;
    for (; T <= 1150; T++) {
        topr_tick(T); /* after the scripted steering (it ends at 1100) */
    }
    const opred_slot *own = &opred_slots[0];
    topr.v[0][0] = topr.v[0][1] = topr.v[0][3] = topr.v[0][4] = topr.v[0][5] = 0;
    topr.v[0][2] = 10710.0;
    topr.push[0] = 3.0; /* about holds 10.7 km/s */
    for (unsigned i = 0; i < 20; i++) {
        topr_tick(T++); /* the speed change itself may reset once */
    }
    const uint64_t jumps = own->resets[OPRED_RESET_JUMP], stale = own->stale;
    topr.stale = 1;
    double last = 0, steps_min = 1e9, steps_max = 0;
    int have = 0;
    for (unsigned i = 0; i < 200; i++) {
        topr_tick(T++);
        const double z = own->display.p[2];
        if (have) {
            const double d = z - last;
            if (d < steps_min) {
                steps_min = d;
            }
            if (d > steps_max) {
                steps_max = d;
            }
        }
        last = z;
        have = 1;
    }
    printf("own predict highway: stale=%llu jumps=%llu display step %.1f..%.1f m\n",
           (unsigned long long)(own->stale - stale),
           (unsigned long long)(own->resets[OPRED_RESET_JUMP] - jumps), steps_min, steps_max);
    assert(own->resets[OPRED_RESET_JUMP] == jumps && own->stale - stale >= 99 && own->stale - stale <= 100);
    assert(steps_min > 0.95 * steps_max &&
           steps_min > 5000.0 * PREDICT_DT); /* every step one even step of motion: no step drawn standing */
    /* Fresh samples again, then steady acceleration at that speed (60 m a step per step): no reset. */
    topr.stale = 0;
    for (unsigned i = 0; i < 10; i++) {
        topr_tick(T++);
    }
    topr.push[0] = 1800.0;
    for (unsigned i = 0; i < 60; i++) {
        topr_tick(T++);
    }
    assert(own->resets[OPRED_RESET_JUMP] == jumps);
    /* A teleport is still one. */
    topr.push[0] = 3.0;
    topr.pose[0].p[0] += 5000.0;
    topr_tick(T++);
    assert(own->resets[OPRED_RESET_JUMP] == jumps + 1);
    topr_teardown();
    *topr_view_index() = saved_view;
    stats.slot = saved_slot;
    stats.issued = saved_issued;
    stats.active = saved_active;
    memcpy(topr_input_bank(), saved_bank, sizeof(saved_bank));
    pnat_base = saved_pnat;
}
/* A ship that stops dead (hand test, 6 Dec): its block holds one pose from here on. The first repeat may be a late sample and
 * is continued; from the second on it stands: no rate, no more 'stale' samples, the drawn ship stays. And a single repeat at
 * the same speed is still one (as test_opred_highway's). */
static void test_opred_stopped(void) {
    unsigned saved_view = *topr_view_index(), saved_slot = stats.slot;
    uint64_t saved_issued = stats.issued;
    int saved_active = stats.active;
    unsigned char saved_bank[0xe0];
    memcpy(saved_bank, topr_input_bank(), sizeof(saved_bank));
    unsigned char *saved_pnat = pnat_base;
    static const double speeds[] = {60.0, 400.0, 2357.0};
    for (unsigned k = 0; k < sizeof(speeds) / sizeof(*speeds); k++) {
        topr_setup(OPRED_OBSERVE, 0);
        uint64_t T = 1;
        for (; T <= 1150; T++) {
            topr_tick(T);
        }
        const opred_slot *own = &opred_slots[0];
        topr.v[0][0] = topr.v[0][1] = topr.v[0][3] = topr.v[0][4] = topr.v[0][5] = 0;
        topr.v[0][2] = speeds[k];
        topr.push[0] = 0;
        for (unsigned i = 0; i < 4; i++) {
            topr_tick(T++);
        }
        if (own->ring[(T - 1) % OPRED_RING].rates[2] * PREDICT_DT <= OPRED_STALE_MOTION) {
            topr_teardown();
            continue;
        }
        /* one repeat, then moving on: continued, not a stop */
        uint64_t stale = own->stale, stopped = own->stopped;
        topr.frozen = 1;
        topr_tick(T++);
        topr.frozen = 0;
        topr_tick(T++);
        topr_tick(T++);
        assert(own->stale == stale + 1 && own->stopped == stopped &&
               own->ring[(T - 1) % OPRED_RING].rates[2] > 0);
        /* it stops dead */
        stale = own->stale;
        topr.frozen = 1;
        topr_tick(T++);
        assert(own->stale == stale + 1 && own->stopped == stopped &&
               own->ring[(T - 1) % OPRED_RING].rates[2] > 0);
        const uint64_t jumps = own->resets[OPRED_RESET_JUMP];
        uint64_t snaps = 0;
        double swing = 0, last = 0;
        for (unsigned i = 0; i < 160; i++) {
            topr_tick(T++);
            const opred_entry *e = &own->ring[(T - 1) % OPRED_RING];
            for (unsigned a = 0; a < OPRED_AXES; a++) {
                assert(fabs(e->rates[a]) < 1e-2); /* at rest from the second repeat on */
            }
            if (i == 0) {
                snaps = own->snaps;
            }
            if (i > 60) {
                const double d = fabs(own->display.p[2] - last);
                if (d > swing) {
                    swing = d;
                }
            }
            last = own->display.p[2];
        }
        printf("own predict stop dead at %.0f m/s: stale %llu stopped %llu snaps after it %llu, drawn step while it stands %.3f m at most\n",
               speeds[k], (unsigned long long)(own->stale - stale),
               (unsigned long long)(own->stopped - stopped), (unsigned long long)(own->snaps - snaps), swing);
        assert(own->stale == stale + 1 && own->stopped == stopped + 1 &&
               own->resets[OPRED_RESET_JUMP] == jumps && own->snaps - snaps <= 1 && swing < 0.05);
        topr_teardown();
        topr.frozen = 0;
    }
    { /* native_gate_own_predict_stop = false: as before, the stop is never taken as one */
        topr_setup(OPRED_OBSERVE, 0);
        opred_stop_rule = 0;
        uint64_t T = 1;
        for (; T <= 1150; T++) {
            topr_tick(T);
        }
        const opred_slot *own = &opred_slots[0];
        topr.v[0][0] = topr.v[0][1] = topr.v[0][3] = topr.v[0][4] = topr.v[0][5] = 0;
        topr.v[0][2] = 2357.0;
        topr.push[0] = 0;
        for (unsigned i = 0; i < 4; i++) {
            topr_tick(T++);
        }
        topr.frozen = 1;
        for (unsigned i = 0; i < 20; i++) {
            topr_tick(T++);
        }
        assert(!own->stopped && own->stale);
        opred_stop_rule = 1;
        topr_teardown();
        topr.frozen = 0;
    }
    *topr_view_index() = saved_view;
    stats.slot = saved_slot;
    stats.issued = saved_issued;
    stats.active = saved_active;
    memcpy(topr_input_bank(), saved_bank, sizeof(saved_bank));
    pnat_base = saved_pnat;
}
/* The choice of the turn model (native_gate_own_predict_turns): a step of slot ring T at this rate, its h-step prediction off by
 * e (the axis model, the rate model, constant velocity), scored as the module does. */
static void topr_choice_step(opred_slot *p, uint64_t T, double rate, double e_axis, double e_rate,
                             double e_held, unsigned autopilot) {
    const double e[3] = {e_axis, e_rate, e_held};
    opred_entry *now = &p->ring[T % OPRED_RING];
    memset(now, 0, sizeof(*now));
    now->tick = T;
    now->valid = now->rates_valid = 1;
    now->autopilot = autopilot;
    for (unsigned i = 0; i < OPRED_AXES; i++) {
        now->rates[i] = rate;
    }
    const opred_entry *made = &p->ring[(T - opred_horizon) % OPRED_RING];
    if (made->tick != T - opred_horizon) {
        return;
    }
    double actual = 0;
    for (uint64_t t = T - opred_horizon + 1; t <= T; t++) {
        actual += p->ring[t % OPRED_RING].rates[0] * PREDICT_DT;
    }
    now->predicted = now->disp_valid = 1;
    now->made = T - opred_horizon;
    for (unsigned k = 0; k < 3; k++) {
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            now->disp[k][i] = actual + e[k];
        }
    }
    opred_rate_score(p, now);
}
static void test_opred_choice(void) {
    static opred_slot s;
    const unsigned saved_horizon = opred_horizon;
    const int saved_armed = opred_armed, saved_stop = opred_stop_rule, saved_turns = opred_turns_rule;
    opred_horizon = 10;
    opred_armed = 0;
    for (unsigned turns = 0; turns < 2; turns++) {
        memset(&s, 0, sizeof(s));
        assert(opred_feel(1, (int)turns, 1, 1, 1));
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            opred_rate_reset(&s.rate[i]);
            s.rate[i].steady = s.rate[i].fitted = OPRED_READY;
        }
        opred_rate *yaw = &s.rate[4];
        uint64_t T = 100;
        /* Turning by hand: the rate model is the best; it draws every axis. */
        for (unsigned n = 0; n < 400; n++, T++) {
            topr_choice_step(&s, T, 0.3 * sin(0.2 * (double)T), 0.05, 0.005, 0.03, 0);
        }
        for (unsigned i = 0; i < OPRED_AXES; i++) {
            assert(opred_rate_use(&s.rate[i]));
        }
        /* A minute straight: only noise, and by it a held rate is the best. The turn keeps its model; before, it lost it. */
        uint64_t checks = yaw->checks;
        for (unsigned n = 0; n < opred_horizon + 2; n++, T++) {
            topr_choice_step(&s, T, 0, 2e-4, 1e-4, 1e-6, 0);
        }
        checks = yaw->checks;
        for (unsigned n = 0; n < 2100; n++, T++) {
            topr_choice_step(&s, T, 0, 2e-4, 1e-4, 1e-6, 0);
        }
        for (unsigned i = 3; i < OPRED_AXES; i++) {
            assert(opred_rate_use(&s.rate[i]) == (int)turns);
        }
        assert(turns ? yaw->checks == checks : yaw->checks == checks + 2100);
        assert(!opred_rate_use(&s.rate[2])); /* the speed axes choose as ever */
        /* Models that differ are told apart without a turn too. */
        topr_choice_step(&s, T, 0, 2e-4, 1e-4, 4e-3, 0);
        ++T;
        assert(yaw->checks > checks);
        for (unsigned n = 0; n < 400; n++, T++) {
            topr_choice_step(&s, T, 0.3 * sin(0.2 * (double)T), 0.05, 0.005, 0.03, 0);
        }
        assert(opred_rate_use(yaw));
        /* The autopilot turns with the stick at rest: the rate model is the worst there. It is not drawn, and the hand keeps its
         * own choice; a prediction across the switch scores in neither. */
        checks = yaw->checks + yaw->ap_checks;
        for (unsigned n = 0; n < opred_horizon; n++, T++) {
            topr_choice_step(&s, T, 0.3 * sin(0.2 * (double)T), 0.02, 0.06, 0.01, 1);
        }
        assert(yaw->checks + yaw->ap_checks == (turns ? checks : checks + opred_horizon));
        for (unsigned n = 0; n < 400; n++, T++) {
            topr_choice_step(&s, T, 0.3 * sin(0.2 * (double)T), 0.02, 0.06, 0.01, 1);
        }
        yaw->ap = turns;
        assert(!opred_rate_use(yaw));
        yaw->ap = 0;
        assert(opred_rate_use(yaw) == (int)turns && yaw->ap_checks == (turns ? 400u : 0u));
    }
    /* Whose autopilot: slot 1's from the bank, slots 2..N from their stores (slots 2, 3 and 8), none of an empty seat. */
    unsigned char *saved_base = pnat_base;
    uint64_t saved_target, target = 0x1234, none = 0;
    pnat_base = image;
    memcpy(&saved_target, X4P(OPRED_BANK_AUTOPILOT), 8);
    memcpy(X4P(OPRED_BANK_AUTOPILOT), &target, 8);
    assert(opred_autopilot(1) == 1);
    memcpy(X4P(OPRED_BANK_AUTOPILOT), &none, 8);
    assert(opred_autopilot(1) == 0);
    memcpy(X4P(OPRED_BANK_AUTOPILOT), &saved_target, 8);
    pnat_base = saved_base;
    const int at = opred_store_offset(OPRED_BANK_AUTOPILOT, 8);
    assert(at >= 0 && (unsigned)at + 8u <= VPL_BLOCK_MAX);
    static const unsigned slots[] = {2, 3, 8};
    for (unsigned k = 0; k < 3; k++) {
        unsigned char kept[8];
        const unsigned slot = slots[k];
        __typeof__(pslots[slot].seated) seated = pslots[slot].seated;
        memcpy(kept, pslots[slot].store + at, 8);
        pslots[slot].seated = 1;
        memcpy(pslots[slot].store + at, &target, 8);
        assert(opred_autopilot(slot) == 1);
        memcpy(pslots[slot].store + at, &none, 8);
        assert(opred_autopilot(slot) == 0);
        pslots[slot].seated = 0;
        assert(opred_autopilot(slot) == 2);
        memcpy(pslots[slot].store + at, kept, 8);
        pslots[slot].seated = seated;
    }
    /* The keys: before the arm any value, afterwards the same only. */
    assert(opred_feel(0, 0, 0, 0, 0) && !opred_stop_rule && !opred_turns_rule && !opred_zones_rule &&
           !opred_smooth_rule && !opred_ramp_rule);
    assert(opred_feel(1, 0, 1, 1, 1) && !opred_feel(2, 0, 1, 1, 1) && !opred_feel(1, -1, 1, 1, 1) &&
           !opred_feel(1, 0, 2, 1, 1) && !opred_feel(1, 0, 1, 3, 1) && !opred_feel(1, 0, 1, 1, 2));
    opred_armed = 1;
    assert(opred_feel(1, 0, 1, 1, 1) && !opred_feel(1, 1, 1, 1, 1) && !opred_feel(0, 0, 1, 1, 1) &&
           !opred_feel(1, 0, 0, 1, 1) && !opred_feel(1, 0, 1, 0, 1) && !opred_feel(1, 0, 1, 1, 0));
    opred_armed = 0;
    assert(opred_feel(1, 1, 1, 1, 1) && opred_ramp_rule);
    opred_armed = saved_armed;
    opred_horizon = saved_horizon;
    opred_stop_rule = saved_stop;
    opred_turns_rule = saved_turns;
    puts("own predict choice: the turn model kept through straight flight, the autopilot's scores apart, slots 1, 2, 3 and 8, keys tests PASS");
}
/* A ramp must preserve the sum of the correction and the in-band part. */
static predict_pose topr_ramp_band(void) {
    /* The in-band part: under the band the whole jump, over it the band along the jump; rotation alike. */
    predict_pose a = {{0, 0, 0}, {1, 0, 0, 0, 1, 0, 0, 0, 1}}, b = a;
    predict_offset band;
    b.p[1] = 0.15;
    opred_band_part(&a, &b, 0.2, 0.003, &band);
    assert(fabs(band.p[1] + 0.15) < 1e-12 && band.p[0] == 0 && band.p[2] == 0);
    b.p[1] = 0.5;
    opred_band_part(&a, &b, 0.2, 0.003, &band);
    assert(fabs(band.p[1] + 0.2) < 1e-12);
    b = a;
    predict_exp((const double[3]){0.002, 0, 0}, b.r);
    opred_band_part(&a, &b, 0.2, 0.003, &band);
    assert(fabs(fabs(band.r[0]) - 0.002) < 1e-9 && !band.p[1]);
    b = a;
    predict_exp((const double[3]){0.01, 0, 0}, b.r);
    opred_band_part(&a, &b, 0.2, 0.003, &band);
    assert(fabs(fabs(band.r[0]) - 0.003) < 1e-9);
    /* With lambda 1 the two parts must account for the whole jump. */
    {
        predict_offset c;
        memset(&c, 0, sizeof(c));
        b = a;
        b.p[0] = 0.7;
        b.p[2] = -0.1;
        assert(!opred_smooth(&c, &a, &b, 1.0, 20, 0.2, 0.003));
        opred_band_part(&a, &b, 0.2, 0.003, &band);
        assert(fabs(c.p[0] + band.p[0] - (a.p[0] - b.p[0])) < 1e-12 &&
               fabs(c.p[2] + band.p[2] - (a.p[2] - b.p[2])) < 1e-12);
    }
    return a;
}

/* Display a stationary slot at each offset with its band enabled, then disable the band. */
static void topr_ramp_slot(unsigned slot, predict_pose a) {
    opred_slot *p = &opred_slots[slot - 1];
    static opred_slot kept;
    kept = *p; /* static: a slot is large */
    opred_armed = 1;
    opred_tau_ms = 150;
    pilot_slot_count = 8;
    stats.issued = 500;
    memset(p, 0, sizeof(*p));
    p->enabled = 1;
    p->ready = 1;
    p->display_tick = 500;
    p->end = a;
    p->end.p[0] = 100;
    p->end.p[1] = 20;
    opred_floats(&p->end, p->shown);
    p->correction.p[2] = 0.4;
    p->band.p[0] = 0.3;
    p->band.r[1] = 0.002;
    float f[12];
    const double lambda1 = exp(1000.0 * PREDICT_DT / 150.0),
                 lambda_h = exp(0.5 * 1000.0 * PREDICT_DT / 150.0);
    /* At -1 the band is full and the correction is one step earlier. */
    assert(opred_display_pose(slot, -1.0, f) && fabs(f[0] - 100.3) < 1e-4 && fabs(f[1] - 20) < 1e-4 &&
           fabs(f[2] - 0.4 * lambda1) < 1e-4);
    {
        double r[9], e[9], w[3];
        for (unsigned i = 0; i < 9; i++) {
            r[i] = (double)f[3 + i];
        }
        predict_mul_transposed(r, a.r, e);
        predict_log(e, w);
        assert(fabs(fabs(w[1]) - 0.002) < 1e-5 && fabs(w[0]) < 1e-5 && fabs(w[2]) < 1e-5);
    }
    /* -0.5: half of it */
    assert(opred_display_pose(slot, -0.5, f) && fabs(f[0] - 100.15) < 1e-4 &&
           fabs(f[2] - 0.4 * lambda_h) < 1e-4);
    /* 0: the step's shown pose (none of it); 0.5 (extrapolate): none of it, the correction decayed */
    assert(opred_display_pose(slot, 0.0, f) && f[0] == (float)100 && f[2] == 0.0f);
    assert(opred_display_pose(slot, 0.5, f) && fabs(f[0] - 100) < 1e-4 && fabs(f[2] - 0.4 / lambda_h) < 1e-4);
    /* the rule off: no in-band part kept, so -1 draws as before */
    memset(&p->band, 0, sizeof(p->band));
    assert(opred_display_pose(slot, -1.0, f) && fabs(f[0] - 100) < 1e-4);
    *p = kept;
}

/* The in-band correction fades from its full value at -1 to zero at 0. */
static void test_opred_ramp(void) {
    const predict_pose a = topr_ramp_band();
    const int saved_armed = opred_armed;
    const unsigned saved_tau = opred_tau_ms, saved_count = pilot_slot_count;
    const uint64_t saved_issued = stats.issued;
    static const unsigned slots[] = {1, 2, 3, 8};
    for (unsigned k = 0; k < 4; k++) {
        topr_ramp_slot(slots[k], a);
    }
    opred_armed = saved_armed;
    opred_tau_ms = saved_tau;
    pilot_slot_count = saved_count;
    stats.issued = saved_issued;
    puts("own predict ramp: position and rotation at -1, -0.5, 0 and above, slots 1, 2, 3 and 8 PASS");
}
/* A zone border at speed (hand test, 6 Dec): X4 hangs the ship in the next zone, its pose in other coordinates. The lead is
 * kept, whatever the turn; with the rule off, or too slow for a border, it starts over. The second border: back again. */
static void test_opred_zones(void) {
    unsigned saved_view = *topr_view_index(), saved_slot = stats.slot;
    uint64_t saved_issued = stats.issued;
    int saved_active = stats.active;
    unsigned char saved_bank[0xe0];
    memcpy(saved_bank, topr_input_bank(), sizeof(saved_bank));
    unsigned char *saved_pnat = pnat_base;
    for (unsigned rule = 0; rule < 2; rule++) {
        topr_setup(OPRED_OBSERVE, 1);
        opred_zones_rule = (int)rule; /* from tick 1010 on both ships fly at 300 m/s and turn */
        uint64_t T = 1;
        for (; T <= 1010; T++) {
            topr_tick(T);
        }
        for (unsigned border = 0; border < 2; border++) {
            for (unsigned s = 0; s < 2; s++) { /* the own ship, then another player's */
                opred_slot *p = &opred_slots[s];
                for (unsigned i = 0; i < 200 && !(p->h_eff == 3.0 && p->ring[(T - 1) % OPRED_RING].rates[2] >
                                                                             2.0 * OPRED_CARRY_MIN);
                     i++) {
                    topr_tick(T++);
                }
                assert(p->h_eff == 3.0 && p->ring[(T - 1) % OPRED_RING].rates[2] > 2.0 * OPRED_CARRY_MIN);
                double rates[OPRED_AXES];
                memcpy(rates, p->ring[(T - 1) % OPRED_RING].rates, sizeof(rates));
                const double lead = p->lead_now_pos;
                const uint64_t resets = p->resets[OPRED_RESET_PARENT], snaps = p->snaps,
                               distrusts = p->distrusts, carried = p->carried;
                topr.pose[s].p[0] += border ? -61000.0 : 61000.0;
                topr.pose[s].p[2] += border ? 17000.0 : -17000.0;
                topr_view(topr_ship[s], topr_zone[border ? 0 : 1], topr_block[s][0], topr_block[s][1]);
                topr_tick(T++);
                const opred_entry *e = &p->ring[(T - 1) % OPRED_RING];
                if (!rule) {
                    assert(p->resets[OPRED_RESET_PARENT] == resets + 1 && p->carried == carried &&
                           p->h_eff < 3.0 && p->lead_now_pos < 0.5 * lead);
                    continue;
                }
                assert(p->resets[OPRED_RESET_PARENT] == resets && p->carried == carried + 1 && p->ready &&
                       p->h_eff == 3.0 && e->rates_valid);
                for (unsigned i = 0; i < OPRED_AXES; i++) {
                    assert(fabs(e->rates[i] - rates[i]) <
                           1e-3 * (1.0 + fabs(rates[i]))); /* the same motion, turning too */
                }
                assert(fabs(p->lead_now_pos - lead) < 0.1 * lead && !e->predicted);
                for (unsigned i = 0; i < 12; i++) {
                    topr_tick(T++);
                    assert(p->h_eff == 3.0 && p->lead_now_pos > 0.5 * lead);
                }
                assert(p->snaps == snaps && p->distrusts == distrusts && p->resets[OPRED_RESET_JUMP] == 0);
            }
        }
        if (rule) { /* nearly at rest: a dock, not a border */
            opred_slot *p = &opred_slots[0];
            const uint64_t resets = p->resets[OPRED_RESET_PARENT], carried = p->carried;
            memset(topr.v[0], 0, sizeof(topr.v[0]));
            memset(topr.u[0], 0, sizeof(topr.u[0]));
            for (unsigned i = 0; i < 3; i++) {
                topr_tick(T++);
            }
            const double *v = p->ring[(T - 1) % OPRED_RING].rates;
            assert(sqrt(predict_dot3(v, v)) < OPRED_CARRY_MIN);
            topr_view(topr_ship[0], topr_zone[1], topr_block[0][0], topr_block[0][1]);
            topr_tick(T++);
            assert(p->resets[OPRED_RESET_PARENT] == resets + 1 && p->carried == carried);
        }
        topr_teardown();
    }
    opred_zones_rule = 1;
    *topr_view_index() = saved_view;
    stats.slot = saved_slot;
    stats.issued = saved_issued;
    stats.active = saved_active;
    memcpy(topr_input_bank(), saved_bank, sizeof(saved_bank));
    pnat_base = saved_pnat;
    puts("own predict zones: the lead kept over a zone border, own and other ships, a reset with the rule off or at a dock tests PASS");
}
static void test_opred_present(void) {
    unsigned saved_view = *topr_view_index(), saved_slot = stats.slot;
    uint64_t saved_issued = stats.issued;
    int saved_active = stats.active;
    int saved_mode = render_rng_mode, saved_installed = render_rng_installed;
    DWORD saved_ui = ui_thread;
    unsigned char saved_bank[0xe0];
    memcpy(saved_bank, topr_input_bank(), sizeof(saved_bank));
    unsigned char *saved_pnat = pnat_base;
    /* Refusals first: no split, observe split, pins; then armed. */
    int saved_rdisp_pins = rdisp_pins_checked;
    render_rng_installed = 0;
    predict_pins_checked = 1;
    rdisp_pins_checked = 1;
    {
        const char *why;
        stats.active = 1;
        stats.issued = 0;
        stats.slot = 1;
        pilot_slot_count = 2;
        pilot_source = PILOT_SOURCE_WIRE;
        pilot_delay = 3;
        pilot_armed = 1;
        pnat_armed = 1;
        pnat_mode = PNAT_MODE_STOCK;
        pstk_capturing = 1;
        pstk_capture_slot = 1;
        pstk_slot_mask = 3;
        assert(!opred_arm(OPRED_PRESENT, 1, 150, 10, &why) && !strcmp(why, "present_without_render_split"));
        render_rng_installed = 1;
        render_rng_mode = RENDER_RNG_OBSERVE;
        assert(!opred_arm(OPRED_PRESENT, 1, 150, 10, &why));
        render_rng_mode = RENDER_RNG_SPLIT;
        predict_pins_checked = 0;
        assert(!opred_arm(OPRED_PRESENT, 1, 150, 10, &why) && !strcmp(why, "present_pins"));
        /* The camera bank's pins too (the bank follows the presented ship): bytes not X4.exe 9.00's refuse present and swap. */
        predict_pins_checked = 1;
        rdisp_pins_checked = -1;
        assert(!opred_arm(OPRED_PRESENT, 1, 150, 10, &why) && !strcmp(why, "present_pins") &&
               !opred_arm(OPRED_SWAP, 1, 150, 10, &why));
        assert(opred_arm(OPRED_OBSERVE, 1, 150, 10, &why));
        opred_armed = 0;
        opred_mode = OPRED_OFF;
        rdisp_pins_checked = 1;
    }
    render_rng_state = 1;
    render_rng_frame = UINT64_MAX;
    ui_thread = GetCurrentThreadId();
    topr_setup(OPRED_PRESENT, 1);
    uint64_t T = 1;
    unsigned shown = 0;
    for (; T <= 300; T++) {
        topr_tick(T);
        float sim[2][32];
        memcpy(sim[0], topr_block[0][0], sizeof(sim[0]));
        memcpy(sim[1], topr_block[1][0], sizeof(sim[1])); /* bank 0 */
        uint64_t applied = opred_present_applied;
        assert(!topr_slot10());
        for (unsigned s = 0; s < 2; s++) {
            float *at = NULL;
            memcpy(&at, topr_ship[s] + PREDICT_VIEW_CACHE + PREDICT_VIEW_BLOCK, 8);
            assert(at == topr_block[s][0] && !memcmp(topr_block[s][0], sim[s], sizeof(sim[s])) &&
                   !opred_owns(topr_ship[s])); /* back after slot 10 */
            if (topr.render_seen[s]) {
                const float *f = topr.render_floats[s];
                for (unsigned r = 0; r < 4; r++) {
                    for (unsigned j = 0; j < 3; j++) {
                        assert(f[4 * r + j] == opred_slots[s].shown[3 * r + j]);
                    }
                }
                assert(f[3] == 1.0f && f[16] == 116.0f + (float)s && f[23] == 123.0f + (float)s &&
                       topr.render_owned[s]); /* the engine's words kept */
                if (!s && T >= 200) {
                    assert(topr_ahead(f, sim[0], sim[0]) >
                           2.0 * 200.0 * PREDICT_DT); /* flying forward: the own ship is drawn ahead */
                }
            } else {
                assert(!memcmp(topr.render_floats[s], sim[s], sizeof(sim[s])));
            }
        }
        if (opred_present_applied > applied) {
            ++shown;
        }
    }
    assert(shown >= 298 && opred_present_restored == opred_present_applied && !opred_present_lost &&
           !opred_failures && opred_check_live());
    assert(opred_present_applied >= 2 * 297);
    /* The own ship's drawn step per frame: one frame a step here, each about a step of its motion, none standing still. */
    {
        const opred_slot *own = &opred_slots[0];
        assert(own->frame_n >= 290 && own->frame_still == 0 && own->frame_max > 0 && own->frame_sum > 0);
    }
    /* A render-only frame: the same tick again, the block still S(T): drawn again; with a display offset the
     * shown pose moves on by that fraction of a step. */
    uint64_t applied = opred_present_applied;
    topr_offset_value = 0.5;
    opred_display_offset = topr_offset;
    assert(!topr_slot10() && opred_present_applied == applied + 2);
    float expected[12];
    assert(opred_display_pose(1, 0.5, expected));
    for (unsigned r = 0; r < 4; r++) {
        for (unsigned j = 0; j < 3; j++) {
            assert(topr.render_floats[0][4 * r + j] == expected[3 * r + j]);
        }
    }
    {
        float now[16] = {0};
        for (unsigned i = 0; i < 12; i++) {
            now[i + i / 3] = opred_slots[0].shown[i];
        }
        float later[16] = {0};
        for (unsigned i = 0; i < 12; i++) {
            later[i + i / 3] = expected[i];
        }
        assert(topr_ahead(later, now, now) > 0.4 * 300.0 * PREDICT_DT);
    } /* half a step at about 300 m/s */
    opred_display_offset = NULL;
    /* The other bank holds the previous step (render-only frame after the publish): accepted, counted. */
    uint64_t previous = opred_present_previous;
    for (unsigned i = 0; i < 12; i++) {
        topr_block[0][0][i + i / 3] = opred_slots[0].prev_floats[i];
    }
    assert(!topr_slot10() && opred_present_previous == previous + 1);
    /* The engine replaces the entry during slot 10: its pointer stands. */
    topr_tick(T++);
    topr.render_overwrite = 1;
    assert(!topr_slot10());
    topr.render_overwrite = 0;
    float *at = NULL;
    memcpy(&at, topr_ship[0] + PREDICT_VIEW_CACHE + PREDICT_VIEW_BLOCK, 8);
    assert(opred_present_lost == 1 && at == topr_foreign && opred_check_live());
    topr_view(topr_ship[0], topr_zone[0], topr_block[0][0], topr_block[0][1]);
    /* An exception in slot 10: both entries back. */
    topr_tick(T++);
    uint64_t restored = opred_present_restored;
    topr.render_throw = 1;
    assert(topr_slot10());
    topr.render_throw = 0;
    assert(opred_present_restored == restored + 2 && !opred_open);
    memcpy(&at, topr_ship[0] + PREDICT_VIEW_CACHE + PREDICT_VIEW_BLOCK, 8);
    assert(at == topr_block[0][0]);
    render_rng_failures = 0;
    render_rng_stage = "idle";
    /* The block changed after slot 6 (not S(T), not the previous step): that ship is drawn simulated. */
    topr_tick(T++);
    topr_block[0][0][0] += 1.0f;
    uint64_t refused = opred_present_refused;
    assert(!topr_slot10() && opred_present_refused == refused + 1 && !topr.render_seen[0] &&
           topr.render_seen[1]);
    /* Another thread, a stale tick: nothing swapped. */
    topr_tick(T++);
    ui_thread = saved_ui == GetCurrentThreadId() ? saved_ui + 1 : saved_ui;
    uint64_t other = opred_present_thread;
    assert(!topr_slot10() && opred_present_thread == other + 1 && !topr.render_seen[0]);
    ui_thread = GetCurrentThreadId();
    stats.issued = T + 3;
    uint64_t stale = opred_present_stale;
    assert(!topr_slot10() && opred_present_stale == stale + 2);
    stats.issued = T - 1;
    /* Swap mode: the same swap, the block's own pose drawn (the census separation run). */
    stats.issued = T - 1;
    opred_mode = OPRED_SWAP;
    topr_tick(T++);
    {
        float sim0[32];
        memcpy(sim0, topr_block[0][0], sizeof(sim0));
        uint64_t before = opred_present_applied;
        assert(!topr_slot10() && opred_present_applied == before + 2 && topr.render_seen[0] &&
               topr.render_seen[1]);
        assert(!memcmp(topr.render_floats[0], sim0, sizeof(sim0)) && opred_check_live());
        char text[8192];
        assert(opred_status(text, sizeof(text)) && !strncmp(text, "mode=swap ", 10));
    }
    opred_mode = OPRED_PRESENT;
    /* A nested entry fails: the gate stops with 184 and nothing presents after it. */
    opred_open = 1;
    assert(!opred_present_enter() && !opred_check_live());
    opred_open = 0;
    uint32_t saved_reason = stats.reason;
    stats.restored = 1;
    render_rng_installed = 0;
    finish(OPRED_STOP_REASON);
    assert(stats.reason == OPRED_STOP_REASON && !stats.active && !opred_present_enter());
    stats.reason = saved_reason;
    topr_teardown();
    render_rng_mode = saved_mode;
    render_rng_installed = saved_installed;
    render_rng_calls = render_rng_steps = render_rng_unknown = render_rng_ids = 0;
    render_rng_frame = UINT64_MAX;
    render_rng_stage = "idle";
    predict_pins_checked = 0;
    rdisp_pins_checked = saved_rdisp_pins;
    ui_thread = saved_ui;
    pnat_base = saved_pnat;
    memcpy(topr_input_bank(), saved_bank, sizeof(saved_bank));
    *topr_view_index() = saved_view;
    stats.slot = saved_slot;
    stats.issued = saved_issued;
    stats.active = saved_active;
}
static void test_opred_arming(void) {
    unsigned saved_slot = stats.slot;
    uint64_t saved_issued = stats.issued;
    int saved_active = stats.active;
    const char *why;
    topr_setup(OPRED_OBSERVE, 1);
    assert(opred_arm(OPRED_OBSERVE, 1, 150, 10, &why)); /* the identical rerun after the UI reload */
    assert(!opred_arm(OPRED_OBSERVE, 0, 150, 10, &why) && !strcmp(why, "armed_differently"));
    topr_teardown();
    stats.active = 1;
    stats.slot = 1;
#define TOPR_REFUSE(setup, expected)                                                   \
    do {                                                                               \
        topr_setup(OPRED_OBSERVE, 1);                                                  \
        opred_armed = 0;                                                               \
        setup;                                                                         \
        assert(!opred_arm(OPRED_OBSERVE, 1, 150, 10, &why) && !strcmp(why, expected)); \
        topr_teardown();                                                               \
    } while (0)
    TOPR_REFUSE(stats.issued = 5, "after_first_tick");
    TOPR_REFUSE(pilot_source = PILOT_SOURCE_SCRIPT, "needs_wire_pilot");
    TOPR_REFUSE(pnat_mode = PNAT_MODE_NATIVE, "needs_stock_capture");
    TOPR_REFUSE(pstk_capturing = 0, "needs_stock_capture");
    TOPR_REFUSE(pstk_capture_slot = 2, "own_slot_not_stock");
    TOPR_REFUSE(pstk_slot_mask = 2, "own_slot_not_stock");
    TOPR_REFUSE(predict_armed = 1, "pilot_predict_armed");
    predict_armed = 0;
#undef TOPR_REFUSE
    topr_setup(OPRED_OBSERVE, 1);
    opred_armed = 0;
    assert(!opred_arm(OPRED_OFF, 1, 150, 10, &why) && !strcmp(why, "mode"));
    assert(!opred_arm(OPRED_OBSERVE, 1, OPRED_TAU_MAX_MS + 1, 10, &why) && !strcmp(why, "range"));
    assert(!opred_arm(OPRED_OBSERVE, 1, 150, 0, &why) && !opred_arm(OPRED_OBSERVE, 1, 150, 31, &why) &&
           !opred_arm(OPRED_OBSERVE, 2, 150, 10, &why));
    /* The cap shortens the horizon below the delay; others off predicts the own slot only. */
    pilot_delay = 12;
    assert(opred_arm(OPRED_OBSERVE, 0, 0, 10, &why) && opred_horizon == 10 && opred_slots[0].enabled &&
           !opred_slots[1].enabled);
    /* The arm the Lua surface uses joins the render frames: display offset and ownership both set. */
    assert(opred_display_offset == NULL && rdisp_owns == NULL);
    assert(opred_arm_joined(OPRED_OBSERVE, 0, 0, 10, &why) && opred_display_offset == rdisp_display_offset &&
           rdisp_owns == opred_owns);
    opred_display_offset = NULL;
    rdisp_owns = NULL;
    /* An adaptive plan's delay replaces the armed one: the horizon follows it, under the same cap. */
    pilot_delay = 6;
    opred_delay_adopted();
    assert(opred_horizon == 6);
    pilot_delay = 12;
    opred_delay_adopted();
    assert(opred_horizon == 10);
    topr_teardown();
    pilot_delay = 6;
    opred_delay_adopted();
    assert(opred_horizon == 0); /* not armed: nothing to follow */
    pilot_delay = 0;
    stats.slot = saved_slot;
    stats.issued = saved_issued;
    stats.active = saved_active;
}
/* Worst-width status and row: four slots, every counter and statistic extreme. */
static void test_opred_widths(void) {
    unsigned saved_count = pilot_slot_count;
    char status[16384], row[2048];
    pilot_slot_count = PILOT_SLOTS;
    opred_armed = 1;
    opred_mode = OPRED_PRESENT;
    opred_horizon = opred_cap = OPRED_HORIZON_MAX;
    opred_tau_ms = OPRED_TAU_MAX_MS;
    pilot_delay = PILOT_DELAY_MAX;
    opred_others = 1;
    opred_stage = "present_restore";
    opred_frames = opred_last_tick = UINT64_MAX;
    opred_failures = INT64_MIN;
    opred_present_calls = opred_present_applied = opred_present_restored = opred_present_lost =
            opred_present_refused = UINT64_MAX;
    opred_present_stale = opred_present_previous = opred_present_thread = UINT64_MAX;
    for (unsigned i = 0; i < PILOT_SLOTS; i++) {
        opred_slot *p = &opred_slots[i];
        memset(p, 0xff, sizeof(*p));
        p->enabled = p->ready = p->checked_now = 1;
        p->h_eff = -1.2345678e-300;
        p->last_pos = p->last_ang = p->lead_now_pos = p->lead_now_ang = -1.2345678e-300;
        for (unsigned k = 0; k < PREDICT_KINDS; k++) {
            p->pos[k].n = p->ang[k].n = 1;
            p->pos[k].sum = p->ang[k].sum = -1.2345678e300;
            p->pos[k].sq = p->ang[k].sq = 1.2345678e300;
            p->pos[k].max = p->ang[k].max = -1.2345678e-300;
        }
        p->lead_pos = p->pos[0];
        p->lead_ang = p->ang[0];
        for (unsigned a = 0; a < OPRED_AXES; a++) {
            p->axis[a].samples = UINT64_MAX;
            p->axis[a].err_model = 0;
            p->axis[a].err_hold = 1;
        }
        p->cmd.samples = UINT64_MAX;
        for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
            p->cmd.err_model[c] = 0;
            p->cmd.err_hold[c] = 1;
        }
    }
    { /* the raw part of the one own slot at its widest */
        opred_slot *p = &opred_slots[0];
        p->raw_valid = 1;
        p->raw_flight = 2;
        for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
            p->raw_u[c] = -1.2345678e-300;
        }
        for (unsigned a = 0; a < OPRED_AXES; a++) {
            p->raw_v[a] = p->raw_lead[a] = -1.2345678e-300;
        }
        for (unsigned r = 0; r < OPRED_RANGES; r++) {
            p->held.range[r] = -1.2345678e-30f;
        }
        for (unsigned c = 0; c < OPRED_CURSOR; c++) {
            p->held.cursor[c] = -1.2345678e-30f;
        }
    }
    int n = opred_status(status, sizeof(status)), m = opred_row(row, sizeof(row));
    assert(n > 0 && n < (int)sizeof(status) && m > 0 && m < (int)sizeof(row) &&
           strstr(status, "ready=3f7f") && strstr(row, " raw=") &&
           !strstr(strstr(row, " raw=") + 1, " raw="));
    printf("own predict worst-case status %d bytes, row %d bytes\n", n, m);
    memset(opred_slots, 0, sizeof(opred_slots));
    opred_armed = 0;
    opred_mode = OPRED_OFF;
    opred_horizon = opred_cap = opred_tau_ms = 0;
    opred_others = 0;
    opred_stage = "off";
    opred_frames = opred_last_tick = 0;
    opred_failures = 0;
    pilot_delay = 0;
    opred_present_calls = opred_present_applied = opred_present_restored = opred_present_lost =
            opred_present_refused = 0;
    opred_present_stale = opred_present_previous = opred_present_thread = 0;
    pilot_slot_count = saved_count;
}
/* Fly a ship, switch to a suit, then return. Check the shared fit, disabled lead and separate fits. */
static unsigned topr_suit_now;
static int topr_suit_of(const unsigned char *object) {
    (void)object;
    return (int)topr_suit_now;
}
static void test_opred_suit_status(int mode) {
    char row[16384];
    assert(opred_status(row, sizeof(row)) > 0);
    static const char *const expected[OPRED_SUIT_MODES] = {" suit=lead/61/2/", " suit=off/61/2/",
                                                           " suit=refit/61/2/"};
    assert(strstr(row, expected[mode]));
}
static void test_opred_suit_round_trip(int mode) {
    assert(opred_suit_set(mode));
    topr_suit_now = 0;
    topr_setup(OPRED_OBSERVE, 0);
    opred_slot *p = &opred_slots[0];
    const double h = (double)opred_horizon;
    uint64_t T = 1;
    for (; T <= 1010; T++) {
        topr_tick(T);
    }
    for (unsigned i = 0; i < 200 && p->h_eff != h; i++) {
        topr_tick(T++);
    }
    assert(p->h_eff == h && p->cmd.samples > 100 && !p->suit && !p->suit_swaps && !p->suit_ticks);
    const opred_models ship = {p->cmd,
                               {p->axis[0], p->axis[1], p->axis[2], p->axis[3], p->axis[4], p->axis[5]},
                               {p->rate[0], p->rate[1], p->rate[2], p->rate[3], p->rate[4], p->rate[5]},
                               1};
    _Static_assert(OPRED_AXES == 6, "six axes");
    topr_suit_now = 1;
    topr_tick(T++);
    assert(p->suit && p->suit_swaps == 1 && p->suit_ticks == 1);
    if (mode == OPRED_SUIT_REFIT) {
        assert(p->other.valid && p->cmd.samples <= 1 && p->axis[2].samples <= 1 &&
               !memcmp(&p->other.cmd, &ship.cmd, sizeof(ship.cmd)));
    } else {
        assert(!p->other.valid && p->cmd.samples >= ship.cmd.samples);
    }
    double least = h;
    for (unsigned i = 0; i < 60; i++) {
        topr_tick(T++);
        if (p->h_eff < least) {
            least = p->h_eff;
        }
    }
    if (mode == OPRED_SUIT_OFF) {
        assert(p->h_eff == 0.0);
    } else {
        assert(least == h &&
               p->h_eff == h); /* the lead as ever ('refit': the models learn the suit, the lead stays) */
    }
    const uint64_t suit_samples = p->cmd.samples;
    topr_suit_now = 0;
    topr_tick(T++);
    assert(!p->suit && p->suit_swaps == 2 && p->suit_ticks == 61);
    if (mode == OPRED_SUIT_REFIT) {
        assert(p->cmd.samples >= ship.cmd.samples && p->cmd.samples <= ship.cmd.samples + 1 &&
               p->other.valid && p->other.cmd.samples == suit_samples &&
               p->axis[2].samples >= ship.axis[2].samples);
    }
    for (unsigned i = 0; i < 40 && p->h_eff != h; i++) {
        topr_tick(T++);
    }
    assert(p->h_eff == h);
    test_opred_suit_status(mode);
    topr_teardown();
}
static void test_opred_suit(void) {
    unsigned saved_view = *topr_view_index(), saved_slot = stats.slot;
    uint64_t saved_issued = stats.issued;
    int saved_active = stats.active;
    unsigned char saved_bank[224];
    memcpy(saved_bank, topr_input_bank(), sizeof(saved_bank));
    unsigned char *saved_pnat = pnat_base;
    int (*saved_of)(const unsigned char *) = opred_suit_of;
    opred_suit_of = topr_suit_of;
    assert(!opred_suit_set(-1) && !opred_suit_set(3) && opred_suit_mode == OPRED_SUIT_LEAD);
    for (int mode = 0; mode < OPRED_SUIT_MODES; mode++) {
        test_opred_suit_round_trip(mode);
    }
    assert(opred_suit_set(OPRED_SUIT_LEAD));
    opred_armed = 1;
    assert(opred_suit_set(OPRED_SUIT_LEAD) && !opred_suit_set(OPRED_SUIT_OFF));
    opred_armed = 0;
    opred_suit_of = saved_of;
    topr_suit_now = 0;
    *topr_view_index() = saved_view;
    stats.slot = saved_slot;
    stats.issued = saved_issued;
    stats.active = saved_active;
    memcpy(topr_input_bank(), saved_bank, sizeof(saved_bank));
    pnat_base = saved_pnat;
    puts("own predict suit: lead, off and refit across a return to the ship PASS");
}
static void test_own_predict(void) {
    test_opred_features();
    test_opred_models();
    test_opred_rate();
    test_opred_observe();
    test_opred_highway();
    test_opred_stopped();
    test_opred_choice();
    test_opred_ramp();
    test_opred_zones();
    test_opred_suit();
    test_opred_present();
    test_opred_arming();
    test_opred_widths();
    printf("own predict features/command and response models/observe end to end/correction policy/reset causes/present swap/arming/widths tests PASS\n");
}
