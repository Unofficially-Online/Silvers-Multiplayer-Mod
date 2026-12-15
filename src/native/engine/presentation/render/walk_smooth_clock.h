/* Display clocks and measurements for the local walking view. */
#ifndef LOCKSTEP_WALK_SMOOTH_CLOCK_H
#define LOCKSTEP_WALK_SMOOTH_CLOCK_H
#define WSM_PULL 0.05
#define WSM_AHEAD 1.5
#define WSM_BEHIND (-1.0)
#define WSM_RESET 2.0
#define WSM_EVEN_WEIGHT (1.0 / 256.0)   /* the moving mean square of the evenness (the pick's score) */
#define WSM_MEAN_WEIGHT (1.0 / 32.0)    /* the moving mean of the speed itself */
#define WSM_STALL 0.25 /* a picture that moved less than this part of the mean speed: a stall */
#define WSM_JUMP 1.75 /* more than this: a jump */
typedef struct {
    int valid;
    double e, offset_max, pull_max;
    int64_t p;
    uint64_t n, resets, ahead, behind;
} wsm_clock_state;
static double wsm_clock_next(wsm_clock_state *c, uint64_t n, double d, int64_t at, int64_t unit) {
    int fresh = !c->valid || unit <= 0 || n < c->n || n > c->n + 4;
    double e = 0;
    if (!fresh) {
        e = c->e + (at > c->p ? (double)(at - c->p) / (double)unit : 0.0);
        const double err = d - e;
        if (!(fabs(err) <= WSM_RESET)) {
            fresh = 1;
        } else {
            if (fabs(err) > c->offset_max) {
                c->offset_max = fabs(err);
            }
            if (WSM_PULL * fabs(err) > c->pull_max) {
                c->pull_max = WSM_PULL * fabs(err);
            }
            e += WSM_PULL * err;
        }
    }
    if (fresh) {
        e = d;
        ++c->resets;
    } else if (e - (double)n > WSM_AHEAD) {
        e = (double)n + WSM_AHEAD;
        ++c->ahead;
    } else if (e - (double)n < WSM_BEHIND) {
        e = (double)n + WSM_BEHIND;
        ++c->behind;
    }
    c->e = e;
    c->valid = 1;
    c->n = n;
    if (fresh || at > c->p) {
        c->p = at;
    }
    return e;
}
/* The evenness of what a shown picture moved, a (a drawn time's advance, or the eye's metres),
 * over the real interval i since the picture before: the judder r = (a - rate * i) / (the mean
 * advance), with rate = mean advance / mean interval (moving means), i.e. how far this picture
 * is off the even motion, in pictures' worth. Counted while rate is over floor. rms of r: 0 is
 * perfectly even; a stall moved less than WSM_STALL of what it should, a jump more than
 * WSM_JUMP. */
typedef struct {
    int have;
    double mean_a, mean_i, ms, sum2, n;
    uint64_t stalls, jumps;
} wsm_even;
static void wsm_even_add(wsm_even *x, double a, double i, double floor) {
    if (!(a == a) || !(i > 0)) {
        return; /* NaN, no interval: nothing */
    }
    if (!x->have) {
        x->mean_a = a;
        x->mean_i = i;
        x->have = 1;
        return;
    }
    const double rate = x->mean_a / x->mean_i;
    if (rate > floor && x->mean_a > 1e-12) {
        const double want = rate * i, r = (a - want) / x->mean_a;
        x->ms += WSM_EVEN_WEIGHT * (r * r - x->ms);
        x->sum2 += r * r;
        x->n += 1.0;
        if (a < WSM_STALL * want) {
            ++x->stalls;
        } else if (a > WSM_JUMP * want) {
            ++x->jumps;
        }
    }
    x->mean_a += WSM_MEAN_WEIGHT * (a - x->mean_a);
    x->mean_i += WSM_MEAN_WEIGHT * (i - x->mean_i);
}
static double wsm_even_rms(const wsm_even *x) {
    return x->n > 0 ? sqrt(x->sum2 / x->n) : 0.0;
}
/* The drawn eye's evenness while it walks (walk=, turn=; walk-smooth-2, 10 Dec): each picture
 * against its two neighbours, judged one picture late. Picture k moved a_k in the real
 * interval i_k; its neighbours' speeds v = a / i; when both are over the floor (the eye walks
 * on both sides of it) the picture should have moved want = i_k (v_(k-1) + v_(k+1)) / 2, and r
 * = a_k / want - 1 is its own speed error (0: even). A stall moved less than WSM_STALL of
 * want, a jump more than WSM_JUMP. wsm_even's moving mean (1/32) took a walk's end for 60-odd
 * standing 'stalls' and a walk's start for 20-odd 'jumps': the first live run (wa1, the rig's
 * stop-and-go walk) had 936 of its 1,225 stalls with the eye standing still. A standing eye
 * now counts nothing (a neighbour under the floor), nor does a start or a stop: only a picture
 * that stands still, or leaps, between two that walk. A sample without an interval (a NaN, a
 * placement) breaks the chain. */
typedef struct {
    unsigned k;
    double a[2], i[2], n, sum2;
    uint64_t stalls, jumps;
} wsm_steady;
static void wsm_steady_add(wsm_steady *x, double a, double i, double floor) {
    if (!(a == a) || !(i > 0)) {
        x->k = 0;
        return;
    }
    if (x->k >= 2) {
        const double v0 = x->a[0] / x->i[0], v2 = a / i;
        if (v0 > floor && v2 > floor) {
            const double want = x->i[1] * 0.5 * (v0 + v2), r = x->a[1] / want - 1.0;
            x->n += 1.0;
            x->sum2 += r * r;
            if (x->a[1] < WSM_STALL * want) {
                ++x->stalls;
            } else if (x->a[1] > WSM_JUMP * want) {
                ++x->jumps;
            }
        }
    }
    x->a[0] = x->a[1];
    x->i[0] = x->i[1];
    x->a[1] = a;
    x->i[1] = i; /* [0] the older, [1] the newer (the next one's middle) */
    if (x->k < 2) {
        ++x->k;
    }
}
static double wsm_steady_rms(const wsm_steady *x) {
    return x->n > 0 ? sqrt(x->sum2 / x->n) : 0.0;
}
/* Even presenting (walk-smooth-2): the midstep picture (render_midstep.h) presented half a
 * step period after the step's own picture. wa1 (two X4 on one PC, a 60 Hz display, the game
 * on time): the step's picture comes 3 to 5 ms after its FrameTick starts, the midstep's 2 to
 * 3 ms after its due time, the due time one frame interval after the FrameTick: so the two
 * pictures of a step were 13-15 and 19-21 ms apart, not 17 and 17. With vsync off the display
 * shows the newest picture at each refresh; a screen replay of wa1's real present times on a
 * 60 Hz grid: 11-14 % of the refreshes repeat a picture, 8-12 % of the pictures are never
 * shown, judder 0.23-0.28 steps whatever the drawn clock. due: the plan's due time; anchor:
 * the step's picture's present (seen, or its FrameTick start plus the measured lag); half:
 * half the step period; lag: the midstep's measured lag from its due time to its present; cap:
 * the most it may be held (half a display refresh: the latency it adds). Only later, never
 * earlier (X4 draws it when it can). Pure; *shift the hold (counter units). */
static inline int64_t wsm_mid_due(int64_t due, int64_t anchor, int64_t half, int64_t lag, int64_t cap,
                                  int64_t *shift) {
    int64_t want = anchor + half - lag, s = want - due;
    if (s < 0) {
        s = 0;
    }
    if (s > cap) {
        s = cap;
    }
    *shift = s;
    return due + s;
}
/* What a picture carries from its slot 10 call to its present (render_display.h's RENDER_PACE
 * queue): the eye clock's drawn time, whether the eye was drawn by it (pick), the own walking
 * eye as drawn in its room (pose: there is one), the picture's kind and a midstep's
 * even-presenting hold. */
typedef struct {
    int has, pick, pose, live, raw[2], kind, shift_us;
    uint64_t seq;
    double d, t[3], yaw, pitch;
    uint64_t sim_tick;
    double look[2], sim_yaw, sim_pitch;
} wsm_item; /* kind: RPACE_KIND_*; shift_us: a midstep's hold */
#endif
