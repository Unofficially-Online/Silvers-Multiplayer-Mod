/* Foot predict, part: the walking bank, as X4's handlers write it. */

/* ---- The walking bank, as X4's handlers write it ---- */

static int fpred_key_index(unsigned id) {
    return id >= 0x1a && id <= 0x24 ? (int)(id - 0x1au) : id == 0x57u ? FPRED_RUN_FORWARD : -1;
}
static double fpred_dead(float x) {
    const double v = (double)x;
    return fabs(v) < 0.05 ? 0.0 : v > 1 ? 1.0 : v < -1 ? -1.0 : v;
}
/* One record (NULL: none) into the bank as X4's handlers write it, then what the update at tick t takes from
 * it. */
static void fpred_fold(fpred_bank *b, const pstk_record *r, uint64_t t, fpred_in *in) {
    b->mouse[0] = b->mouse[1] = 0.0f;
    for (unsigned i = 0; r && i < r->count && i < PSTK_EVENTS_MAX; i++) {
        const pstk_event *e = &r->events[i];
        if (e->kind == PSTK_SPACE && e->id == 0xd) {
            memset(b, 0, sizeof(*b));
            continue;
        } /* the FIRST_PERSON edge: d7d6c0 resets the bank */
        if (e->kind == PSTK_ACTION && e->id == 0xdc) {
            b->run = (unsigned char)!b->run;
            continue;
        } /* FP_RUN */
        if (e->kind == PSTK_STATE) {
            const int k = fpred_key_index(e->id);
            if (k < 0) {
                continue;
            }
            const unsigned char on = e->value != 0;
            if (on && k == FPRED_FORWARD) { /* the double tap */
                if (b->tapped && t >= b->tap && (double)(t - b->tap) * gate_tick_dt() < FPRED_TAP_S - 1e-9) {
                    b->run = 1;
                }
                b->tap = t;
                b->tapped = 1;
            }
            if (on && k == FPRED_RUN_FORWARD) {
                b->run = 1;
            }
            b->key[k] = on;
            continue;
        }
        if (e->kind == PSTK_RANGE) {
            float f;
            memcpy(&f, &e->value, 4);
            if (!isfinite(f)) {
                continue;
            }
            if (e->id == 7) {
                b->mouse[0] = f;
            } else if (e->id == 8) {
                b->mouse[1] = f;
            } else if (e->id >= 0xd && e->id <= 0x10) {
                b->axis[e->id - 0xd] = f;
            }
        }
    }
    const unsigned char *k = b->key;
    const int fk = k[FPRED_FORWARD] || k[FPRED_RUN_FORWARD], bk = k[FPRED_BACK], sl = k[FPRED_STRAFE_LEFT],
              sr = k[FPRED_STRAFE_RIGHT];
    memset(in, 0, sizeof(*in));
    if (fk || bk) {
        in->fwd = fk && !bk ? 1.0 : bk && !fk ? -1.0 : 0.0;
    } else if ((in->fwd = -fpred_dead(b->axis[2])) != 0) {
        in->analog |= 1; /* FP_WALK: 0x38f4e68 = -value */
    }
    if (sl || sr) {
        in->strafe = (double)sr - (double)sl;
    } else if ((in->strafe = fpred_dead(b->axis[3])) != 0) {
        in->analog |= 2;
    }
    if (k[FPRED_TURN_LEFT] || k[FPRED_TURN_RIGHT]) {
        in->turn = (double)k[FPRED_TURN_RIGHT] - (double)k[FPRED_TURN_LEFT];
    } else {
        in->turn = fpred_dead(b->axis[0]);
    }
    if (k[FPRED_LOOK_UP] || k[FPRED_LOOK_DOWN]) {
        in->look = (double)k[FPRED_LOOK_UP] - (double)k[FPRED_LOOK_DOWN];
    } else {
        in->look = -fpred_dead(b->axis[1]);
    }
    if (!(in->fwd > 1e-6)) {
        b->run = 0; /* d80456: no run unless forward */
    }
    in->run = b->run;
    in->slow = k[FPRED_SLOW];
    in->crouch = k[FPRED_CROUCH];
    in->mouse[0] = b->mouse[0];
    in->mouse[1] = b->mouse[1];
}
static const fpred_in *fpred_in_at(const fpred_slot *p, uint64_t t) {
    const unsigned i = (unsigned)(t % FPRED_HIST);
    return p->bank_valid && t && p->hist_tick[i] == t ? &p->hist[i] : NULL;
}
/* The applied records through n into the bank (a new start, empty, FPRED_HIST/2 back after a long gap). */
static void fpred_bank_to(fpred_slot *p, unsigned slot, uint64_t n) {
    if (!p->bank_valid || n < p->bank_tick || n - p->bank_tick > FPRED_HIST / 2) {
        memset(&p->bank, 0, sizeof(p->bank));
        p->bank_tick = n > FPRED_HIST / 2 ? n - FPRED_HIST / 2 : 0;
        p->bank_valid = 1;
        ++fpred_bank_starts;
    }
    for (uint64_t t = p->bank_tick + 1; t <= n; t++) {
        pstk_record r;
        const int have = opred_record_applied(slot, t, &r);
        fpred_in in;
        if (!have) {
            ++fpred_norecord;
        }
        fpred_fold(&p->bank, have ? &r : NULL, t, &in);
        const unsigned i = (unsigned)(t % FPRED_HIST);
        p->hist[i] = in;
        p->hist_bank[i] = p->bank;
        p->hist_tick[i] = t;
    }
    p->bank_tick = n;
}
