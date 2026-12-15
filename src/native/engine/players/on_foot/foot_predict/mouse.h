/* Foot predict, part: the mouse since the step. */

/* ---- The mouse since the step ---- */

static int fpred_raw[2], fpred_raw_ok;
static uint64_t fpred_raw_tick, fpred_live_frames;
static float fpred_sens[2];
static double fpred_raw_yes[2], fpred_raw_against[2], fpred_raw_none[2];
static int (*fpred_raw_test)(int counts[2], float sens[2]); /* tests: in place of X4's input object */
static int fpred_raw_read(int c[2], float sens[2]) {
    if (fpred_raw_test) {
        return fpred_raw_test(c, sens);
    }
    unsigned char *const input = pfoot_input(), look = 0, seen = 0;
    return input && read_local(input + FPRED_RAW_LOOK, &look, 1) && look &&
           read_local(input + FPRED_RAW_SEEN, &seen, 1) && seen && read_local(input + FPRED_RAW, c, 8) &&
           abs(c[0]) < 20000 && abs(c[1]) < 20000 && pfoot_sensitivity(input, 7, &sens[0]) &&
           pfoot_sensitivity(input, 8, &sens[1]) && isfinite(sens[0]) && isfinite(sens[1]) && sens[0] > 0 &&
           sens[1] > 0;
}
/* An axis's counters are the next record's: 1, with the sign changed: -1, not shown to be: 0. */
static int fpred_raw_sign(unsigned axis) {
    const double yes = fpred_raw_yes[axis], against = fpred_raw_against[axis], none = fpred_raw_none[axis];
    return yes >= 3 && yes > 4 * (against + none) ? 1 : against >= 3 && against > 4 * (yes + none) ? -1 : 0;
}
/* Step n, its record captured: the counters as the last frame before it saw them, against that record. */
/* Fall back to the fitted scale only when the counters consistently explain the input record. */
static double fpred_raw_scale(unsigned axis) {
    const fpred_fit *f = &fpred_raw_fit[axis];
    const double k = fpred_fit_gain(f);
    return fpred_raw_scale_on && f->n >= 8.0 && fpred_fit_unexplained(f) <= 0.2 && fabs(k) >= 0.2 &&
                           fabs(k) <= 1.0
                   ? k
                   : 0.0;
}
static double fpred_raw_k(unsigned axis) {
    const int sign = fpred_raw_sign(axis);
    return sign ? (double)sign : fpred_raw_scale(axis);
}

static void fpred_raw_judge(unsigned slot, uint64_t n) {
    pstk_record r;
    fpred_bank bank;
    fpred_in in;
    if (!fpred_raw_ok || fpred_raw_tick + 1 != n || !opred_record_pending(slot, 1, n + pilot_delay, &r)) {
        return;
    }
    memset(&bank, 0, sizeof(bank));
    fpred_fold(&bank, &r, n, &in);
    for (unsigned axis = 0; axis < 2; axis++) {
        if (abs(fpred_raw[axis]) < FPRED_RAW_MIN) {
            continue;
        }
        const double want = (double)fpred_raw[axis] * (double)fpred_sens[axis], got = in.mouse[axis];
        fpred_fit_add(&fpred_raw_fit[axis], want, got);
        fpred_raw_yes[axis] *= 0.97;
        fpred_raw_against[axis] *= 0.97;
        fpred_raw_none[axis] *= 0.97;
        *(fabs(got) < 0.8 * fabs(want) ? &fpred_raw_none[axis]
          : got * want > 0             ? &fpred_raw_yes[axis]
                                       : &fpred_raw_against[axis]) += 1.0;
    }
}
