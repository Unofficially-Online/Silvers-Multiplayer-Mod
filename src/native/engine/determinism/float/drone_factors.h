/* Drone factors: the four float factors of the attack strength's drone path, computed as Windows X4 does.
 * Windows and Linux X4 round these four differently; one strict source gives both executables Windows' bits.
 * Use it through the fp redirect's drone sites; it is pure arithmetic with its own known answers.
 * Turn on: native_gate_fp_redirect_drones = 'redirect'; off by default, on in mixed Windows/Linux play.
 * Limits: strict IEEE single precision only; the build stops on fast-math, FMA or wider float evaluation.
 * History: docs/native/history/drone_factors.md */

/* Entry points (callers in determinism/float/fp_redirect.h).
 *   fdr_value(kind, in)              fdr_seen, from the drone stubs: one factor, on X4's attack thread
 *   fdr_selftest()                   fdr_arm_ready, once at the arm: 1 when this build gets the known answers
 *   fdr_keep, fdr_spread, fdr_miss   the four factors' arithmetic; also the tests */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_fp_redirect_drones  'redirect': these factors replace X4's on both executables; off by
 *                                   default, set by tools/build_play_overlay.py in mixed Windows/Linux play
 * The sites are in determinism/float/fp_redirect_win.h and linux/gate_fp_redirect.h. */
#ifndef LOCKSTEP_DRONE_FACTORS_H
#define LOCKSTEP_DRONE_FACTORS_H
#include <float.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* ---- Strict float build ---- */

#if defined(__FAST_MATH__) || !defined(FLT_EVAL_METHOD) || FLT_EVAL_METHOD != 0
#error "determinism/float/drone_factors.h needs strict IEEE single precision (no fast-math, FLT_EVAL_METHOD 0)"
#endif
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
#if defined(__FMA__)
#error "determinism/float/drone_factors.h: build without FMA (a contracted multiply-add would round once)"
#endif

/* ---- Constants: the bits the Windows image holds ---- */

#define FDR_HUNDREDTH 0x1.47ae14p-7f /* 0x3c23d70a: Windows [0x2cbe1a4] */
#define FDR_INV_PI 0x1.45f306p-2f /* 0x3ea2f983: Windows [0x2cbe394] */
#define FDR_MISS_SLOPE 0x1.a36e30p-12f /* 0x39d1b718: Windows [0x2cbe0b8] = 0.3/750 rounded */
#define FDR_MISS_CAP 0x1.333334p-2f /* 0x3e99999a: 0.3 */

/* ---- The four factors ---- */

/* What survives of a percentage p lost: (100 - p) / 100, as Windows evaluates it. */
static float fdr_keep(float p) {
    return (100.0f - p) * FDR_HUNDREDTH;
}
/* The spread's angle factor: s / pi, as Windows evaluates it. */
static float fdr_spread(float s) {
    return s * FDR_INV_PI;
}
/* The miss threshold of p16: 0 up to 250, 0.3 from 1000, linear between. An unordered p16 takes the 0 branch,
 * as X4's own jump does. */
static float fdr_miss(float p16) {
    if (!(p16 > 250.0f)) {
        return 0.0f;
    }
    if (!(p16 < 1000.0f)) {
        return FDR_MISS_CAP;
    }
    return (p16 - 250.0f) * FDR_MISS_SLOPE;
}
enum {
    FDR_SPREAD = 0,
    FDR_TIME = 1,
    FDR_ROLL = 2,
    FDR_MISS = 3,
    FDR_SITES = 4
};
static float fdr_value(unsigned kind, float in) {
    return kind == FDR_SPREAD ? fdr_spread(in) : kind == FDR_MISS ? fdr_miss(in) : fdr_keep(in);
}

/* ---- Known answers ---- */

/* 1 when this build computes every known answer; each is one that Linux's order gets wrong by an ulp (the cases
 * are in the history). The inputs pass through a volatile, so the compiler's own folding is not what is tested. */
static int fdr_selftest(void) {
    static const struct {
        unsigned kind;
        uint32_t in, out;
    } kat[] = {{FDR_ROLL, 0x40992f02u, 0x3f73beccu},   {FDR_TIME, 0x42053333u, 0x3f2ac082u},
               {FDR_SPREAD, 0x40400000u, 0x3f747644u}, {FDR_MISS, 0x43c80000u, 0x3d75c290u},
               {FDR_MISS, 0x44160000u, 0x3e0f5c29u},   {FDR_MISS, 0x437a0000u, 0x00000000u},
               {FDR_MISS, 0x447a0000u, 0x3e99999au},   {FDR_MISS, 0x42c80000u, 0x00000000u},
               {FDR_TIME, 0x00000000u, 0x3f800000u}};
    for (unsigned i = 0; i < sizeof(kat) / sizeof(kat[0]); i++) {
        volatile uint32_t in = kat[i].in;
        uint32_t b = in, o;
        float f;
        memcpy(&f, &b, 4);
        const float r = fdr_value(kat[i].kind, f);
        memcpy(&o, &r, 4);
        if (o != kat[i].out) {
            return 0;
        }
    }
    /* One whole drone factor: f = 0.9 * (keep(x) * 1.0) = 0x3f5b5eea (Linux 0x3f5b5eeb). */
    volatile uint32_t xb = 0x40992f02u, gb = 0x3f666666u;
    uint32_t a = xb, g = gb, o;
    float x, f31;
    memcpy(&x, &a, 4);
    memcpy(&f31, &g, 4);
    const float f = f31 * (fdr_keep(x) * 1.0f);
    memcpy(&o, &f, 4);
    return o == 0x3f5b5eeau;
}
#endif
