/* Render display, part: the frame's display offset and the display clocks (gap, steady,
 * smooth, auto) with their judder. */

/* ---- The frame's display offset ---- */

/* The time one step's motion is spread over (QPC units). 'classic': the tick. 'even' / 'frames': the steps'
 * measured period while the session runs below the tick rate (rmid_unit: a fast mean,
 * presentation/render/render_midstep.h; more than 2% over the tick, at most RF_PERIOD_TICKS ticks). With the
 * tick as the unit a session at 15 steps a second drew the whole step's motion in the first half of each
 * period and stood still in the second: every extra frame after it showed the same picture (a fast PC waiting
 * for a slow one draws most of its frames there). Pure but for the two words it reads. */
static int64_t rdisp_unit_of(int64_t step, int64_t unit) {
    if (rf_pacing == RF_PACING_CLASSIC || step <= 0) {
        return step;
    }
    if (unit <= step + step / 50) {
        return step;
    }
    return unit < RF_PERIOD_TICKS * step ? unit : RF_PERIOD_TICKS * step;
}
static int64_t rdisp_unit(int64_t step) {
    return rdisp_unit_of(step, InterlockedCompareExchange64(&rmid_unit, 0, 0));
}
/* A render-only frame's: its picture is the one of the step that just ran, shown until the next step's
 * picture comes, a time that is the NEXT step's period (the passes' join after that step included):
 * rmid_unit_gap when the periods are kept per phase of the pass stride
 * (presentation/render/render_midstep.h), else the unit above. */
static int64_t rdisp_unit_gap(int64_t step) {
    const int64_t gap = InterlockedCompareExchange64(&rmid_unit_gap, 0, 0);
    return gap > 0 ? rdisp_unit_of(step, gap) : rdisp_unit(step);
}
static double rdisp_time_offset(void) {
    int64_t step = gate_tick_hz ? rf_freq() / (int64_t)gate_tick_hz : 0;
    if (step <= 0) {
        return 0;
    }
    step = rdisp_unit_gap(step);
    double s = (double)(rf_present_estimate() - rf_gap_first) /
               (double)step; /* presentation/render/render_frames.h: when this picture is shown */
    return s < 0 ? 0 : s > 1 ? 1 : s;
}

/* ---- The display clock (native_gate_render_clock) and its judder ---- */

/* 'gap': s anchored at each step's presentation, the step frame 0, the gap's frames about 0.5
 * and 1. 'steady': one clock for every frame from its presentation time, slewed towards s =
 * RDISP_CLOCK_TARGET. Either way RENDER_DISPLAY counts the judder: the drawn time's advance between two
 * frames against the real one. */
#include "presentation/render/render_display/c_shared_clock.h"
/* This frame's presentation (performance counter). */
static int64_t rdisp_present_at(void) {
    if (InterlockedCompareExchange(&rmid_open, 0, 0)) {
        return rmid_present; /* a midstep frame: its draw's due time */
    }
    if (rdisp_render_frame) {
        return rf_present_estimate();
    }
    const int64_t now = rf_qpc(),
                  next = rf_last_start + rf_interval; /* a step's picture: the next frame's start */
    return next > now ? next : now;
}
/* The smooth clock's presentation of this frame: a midstep frame's due time, a render-only frame's as above,
 * and a step's picture at the next FrameTick: the next step's pace deadline when one holds and no render-only
 * frame fits before it (the render-only planner's rule), else the next frame's start. (rdisp_present_at took
 * the next frame's start from the previous frame's actual start, the midstep draw's, so a step frame's
 * estimate carried the midstep's timer lateness, which its own present does not: a paced solo battle drew
 * speed p10/p90 0.73/1.27 against gap's 0.95/1.05.) */
static int64_t rdisp_present_smooth(void) {
    if (InterlockedCompareExchange(&rmid_open, 0, 0)) {
        return rmid_present;
    }
    if (rdisp_render_frame) {
        return rf_present_estimate();
    }
    const int64_t now = rf_qpc(),
                  due = gate_tick_hz ? gate_pace_peek(&gate_pace, now, rf_freq(), (unsigned)gate_tick_hz) : 0;
    int64_t next = rf_last_start + rf_interval;
    if (next < now) {
        next = now;
    }
    return due > now && next + rf_estimate > due ? due : next;
}
/* The steady clock's s for a frame presented at present, N = n, a step = step counter units. */
static double rdisp_steady(int64_t present, uint64_t n, int64_t step) {
    if (step <= 0) {
        return 0;
    }
    double s = RDISP_CLOCK_TARGET;
    if (rdisp_clock_valid && n >= rdisp_clock_n && n <= rdisp_clock_n + 4) {
        s = (double)(present - rdisp_clock_base) / (double)step - (double)n;
        if (!(fabs(s - RDISP_CLOCK_TARGET) <= 2.0)) {
            rdisp_clock_valid = 0;
        }
    } else {
        rdisp_clock_valid = 0;
    }
    if (!rdisp_clock_valid) {
        rdisp_clock_base = present - (int64_t)(((double)n + RDISP_CLOCK_TARGET) * (double)step);
        s = RDISP_CLOCK_TARGET;
        rdisp_clock_valid = 1;
        ++rdisp_clock_resets;
    } else {
        rdisp_clock_base += (int64_t)(RDISP_CLOCK_GAIN * (s - RDISP_CLOCK_TARGET) * (double)step);
    }
    rdisp_clock_n = n;
    return s < 0 ? 0 : s > 1 ? 1 : s;
}
/* 'smooth' (opt-in): one clock for every frame at the steps' measured rate (rmid_period), pulled towards
 * N + RDISP_CLOCK_TARGET by RDISP_SMOOTH_GAIN; anew when more than 2 steps off. */
static double rdisp_smooth(int64_t present, uint64_t n, int64_t step, int64_t period) {
    if (step <= 0) {
        return 0;
    }
    const int64_t unit = period > step / 2 && period < 4 * step ? period : step;
    int fresh = !rdisp_clock_valid || n < rdisp_clock_n || n > rdisp_clock_n + 4;
    double d = 0;
    if (!fresh) {
        d = rdisp_smooth_d +
            (present > rdisp_smooth_p ? (double)(present - rdisp_smooth_p) / (double)unit : 0.0);
        const double error = (double)n + RDISP_CLOCK_TARGET - d;
        if (!(fabs(error) <= 2.0)) {
            fresh = 1;
        } else {
            d += RDISP_SMOOTH_GAIN * error;
        }
    }
    if (fresh) {
        d = (double)n + RDISP_CLOCK_TARGET;
        rdisp_clock_valid = 1;
        ++rdisp_clock_resets;
    }
    double s = d - (double)n;
    if (s < 0) {
        s = 0;
    } else if (s > 1) {
        s = 1;
    }
    rdisp_smooth_d = (double)n + s;
    if (fresh || present > rdisp_smooth_p) {
        rdisp_smooth_p = present;
    }
    rdisp_clock_n = n;
    return s;
}
/* 'auto' (opt-in): 'gap' while the game keeps the tick, 'smooth' while it is behind (the last second's mean
 * step period over 105% of the tick; back under 102%). The switch to 'smooth' continues from the picture
 * shown. */
static int rdisp_auto_is_behind(uint64_t window_mean_us, unsigned hz) {
    const uint64_t tick_us = hz ? 1000000u / hz : 0;
    if (!tick_us || !window_mean_us) {
        if (rdisp_auto_behind) {
            ++rdisp_auto_switches;
        }
        return rdisp_auto_behind = 0;
    }
    const int was = rdisp_auto_behind;
    if (!was && window_mean_us * 100 > tick_us * 105) {
        rdisp_auto_behind = 1;
    } else if (was && window_mean_us * 100 < tick_us * 102) {
        rdisp_auto_behind = 0;
    }
    if (was != rdisp_auto_behind) {
        ++rdisp_auto_switches;
    }
    return rdisp_auto_behind;
}
/* Slot 10: this picture's offset under 'best'; alt gets both clocks' drawn times (N + s) for the score. */
static double rdisp_best(int64_t present, uint64_t n, int64_t step, double gap, double alt[2]) {
    if (InterlockedExchange(&rdisp_best_rebase, 0) &&
        step > 0) {   /* steady continues from the picture gap would draw */
        rdisp_clock_base = present - (int64_t)(((double)n + gap) * (double)step);
        rdisp_clock_n = n;
        rdisp_clock_valid = 1;
    }
    const double steady = rdisp_steady(present, n, step);
    alt[0] = (double)n + gap;
    alt[1] = (double)n + steady;
    const int pick = InterlockedCompareExchange(&rdisp_best_pick, 0, 0) != 0;
    ++rdisp_best_frames[pick];
    return pick ? steady : gap;
}
/* While anchored: the smooth clock takes the drawn time as its own (no clamp, no pull), so it continues from
 * it. */
static void rdisp_smooth_follow(int64_t present, uint64_t n, double s) {
    rdisp_smooth_d = (double)n + s;
    rdisp_clock_n = n;
    rdisp_clock_valid = 1;
    if (present > rdisp_smooth_p) {
        rdisp_smooth_p = present;
    }
}
/* The drawn time's advance from the previous frame against the presentation's (both in steps). */
static void rdisp_judder_note(int64_t present, uint64_t n, double s, int64_t step) {
    const double d = (double)n + s;
    if (step > 0 && rdisp_judder_valid && n >= rdisp_judder_last_n && n <= rdisp_judder_last_n + 2 &&
        present > rdisp_judder_last_p) {
        const double advance = d - rdisp_judder_last_d,
                     j = advance - (double)(present - rdisp_judder_last_p) / (double)step;
        ++rdisp_judder_n;
        rdisp_judder_sum2 += j * j;
        if (fabs(j) > rdisp_judder_max) {
            rdisp_judder_max = fabs(j);
        }
        if (advance < 0.05) {
            ++rdisp_judder_stalls;
        } else if (advance > 0.95) {
            ++rdisp_judder_skips;
        }
    }
    rdisp_judder_valid = step > 0;
    rdisp_judder_last_d = d;
    rdisp_judder_last_p = present;
    rdisp_judder_last_n = n;
}
