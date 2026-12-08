/* Spline length: X4's spline length sums in one fixed order, so Windows and Linux store the same bits.
 * The two X4 builds round these sums and quotients in other orders, so a highway or a path differs by an ulp.
 * The float redirect (fp_redirect) uses it for segment, handle and arc lengths and for the knot weights.
 * Turn on: native_gate_fp_redirect = 'redirect'; off by default, on in mixed Windows and Linux games.
 * Limits: strict single precision; the build stops on fast-math or excess precision.
 * History: docs/native/history/spline_length.md */

/* Entry points (callers in determinism/float/fp_redirect.h, while the redirect compares).
 *   sl_length(points), sl_stored_linux, _windows   fr_len_seen: the segment length Set stores
 *   sl_handle(d)                                   fr_handle_seen: a third of the chord, as Linux divides
 *   sl_arc_length(coefficients, n)                 fr_bl_seen: ComputeLength(n)'s arc length
 *   sl_affine_weight(sum, dp)                      fr_aff_seen: one knot pair's weight in AffineSpline
 *   sl_sqrt(x)                                     also fr_box_radius (fp_redirect_win.h)
 * The _windows and _pairwise forms are Windows' own orders, for the tests.
 * Every expression's order is the specification: never re-associate, commute or turn a division into a
 * multiply. */

#ifndef X4_LOCKSTEP_SPLINE_LENGTH_H
#define X4_LOCKSTEP_SPLINE_LENGTH_H
#include <float.h>
#include <stdint.h>
#include <string.h>
#include <xmmintrin.h>

/* ---- Strict single precision ---- */

#if defined(__FAST_MATH__) || !defined(FLT_EVAL_METHOD) || FLT_EVAL_METHOD != 0
#error "determinism/float/spline_length.h needs strict IEEE single precision (no fast-math, FLT_EVAL_METHOD 0)"
#endif
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
#define SL_ONE 0x3f800000u
static inline float sl_sqrt(float x) {
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x)));
} /* SQRTSS: correctly rounded */

/* ---- Segment length (Set) ---- */

/* |b - a| as Set computes it: lane products, then lane 0 + (lane 1 + lane 2). */
static inline float sl_distance(const float *a, const float *b) {
    const float x = b[0] - a[0], y = b[1] - a[1], z = b[2] - a[2];
    const float xx = x * x, yy = y * y, zz = z * z;
    return sl_sqrt(xx + (yy + zz));
}
/* The length before the zero rule, from the four control points (16 bytes each, lanes 0-2 used). */
static inline uint32_t sl_length(const unsigned char points[64]) {
    float p[4][4];
    memcpy(p, points, 64);
    const float d10 = sl_distance(p[0], p[1]), d21 = sl_distance(p[1], p[2]), d32 = sl_distance(p[2], p[3]),
                d30 = sl_distance(p[0], p[3]);
    const float len = (((d10 + d21) + d32) + d30) * 0.5f;
    uint32_t bits;
    memcpy(&bits, &len, 4);
    return bits;
}
/* Windows' inlined association, for the tests: ((d21 + d10) + (d30 + d32)) * 0.5. */
static inline uint32_t sl_length_pairwise(const unsigned char points[64]) {
    float p[4][4];
    memcpy(p, points, 64);
    const float d10 = sl_distance(p[0], p[1]), d21 = sl_distance(p[1], p[2]), d32 = sl_distance(p[2], p[3]),
                d30 = sl_distance(p[0], p[3]);
    const float len = ((d21 + d10) + (d30 + d32)) * 0.5f;
    uint32_t bits;
    memcpy(&bits, &len, 4);
    return bits;
}

/* ---- Handle length ---- */

/* A third of the segment's chord d where the caller left a handle 0: Linux divides by 3. */
static inline uint32_t sl_handle(uint32_t d_bits) {
    float d, s;
    memcpy(&d, &d_bits, 4);
    s = d / 3.0f;
    uint32_t bits;
    memcpy(&bits, &s, 4);
    return bits;
}
/* Windows multiplies by its rounded reciprocal k, for the tests. */
static inline uint32_t sl_handle_windows(uint32_t d_bits, uint32_t k_bits) {
    float d, k, s;
    memcpy(&d, &d_bits, 4);
    memcpy(&k, &k_bits, 4);
    s = d * k;
    uint32_t bits;
    memcpy(&bits, &s, 4);
    return bits;
}

/* ---- Arc length (ComputeLength) ---- */

/* One chord |D(a, b)| of the cubic with coefficients A, B, C (cubic, quadratic, linear; 4 lanes each). */
static inline float sl_bezier_chord(const float *c, float a, float b) {
    const float d1 = a - b, a2 = a * a, b2 = b * b, d2 = a2 - b2, d3 = a * a2 - b * b2;
    const float x = (d1 * c[8] + d2 * c[4]) + d3 * c[0], y = (d1 * c[9] + d2 * c[5]) + d3 * c[1],
                z = (d1 * c[10] + d2 * c[6]) + d3 * c[2];
    const float xx = x * x, yy = y * y, zz = z * z;
    return sl_sqrt(xx + (yy + zz));
}
/* The arc length as n chords, with u_i = i/n as Linux takes it. */
static inline uint32_t sl_arc_length(const unsigned char coefficients[48], uint32_t n) {
    float c[12];
    memcpy(c, coefficients, 48);
    const float nf = (float)n;
    float len = 0.0f;
    for (uint32_t i = 0; i < n; i++) {
        len = sl_bezier_chord(c, (float)i / nf, (float)(i + 1u) / nf) + len;
    }
    uint32_t bits;
    memcpy(&bits, &len, 4);
    return bits;
}
/* Windows' form, for the tests: k = 1/n, u_i = i*k. */
static inline uint32_t sl_arc_length_windows(const unsigned char coefficients[48], uint32_t n) {
    float c[12];
    memcpy(c, coefficients, 48);
    float len = 0.0f;
    if (n) {
        const float k = 1.0f / (float)n;
        for (uint32_t i = 0; i < n; i++) {
            len = sl_bezier_chord(c, (float)i * k, (float)(i + 1u) * k) + len;
        }
    }
    uint32_t bits;
    memcpy(&bits, &len, 4);
    return bits;
}

/* ---- Knot weight (AffineSpline) ---- */

/* One knot pair's weight dp / (sum * 0.5), one rounding as Linux does. */
static inline uint32_t sl_affine_weight(uint32_t sum_bits, uint32_t dp_bits) {
    float sum, dp, q;
    memcpy(&sum, &sum_bits, 4);
    memcpy(&dp, &dp_bits, 4);
    q = dp / (sum * 0.5f);
    uint32_t bits;
    memcpy(&bits, &q, 4);
    return bits;
}
/* Windows' (2 / sum) * dp, for the tests. */
static inline uint32_t sl_affine_weight_windows(uint32_t sum_bits, uint32_t dp_bits) {
    float sum, dp, q;
    memcpy(&sum, &sum_bits, 4);
    memcpy(&dp, &dp_bits, 4);
    q = (2.0f / sum) * dp;
    uint32_t bits;
    memcpy(&bits, &q, 4);
    return bits;
}

/* ---- The stored length: 1.0 where the length is 0 (Windows also where it is NaN) ---- */

static inline int sl_is_zero(uint32_t bits) {
    return (bits & 0x7fffffffu) == 0;
}
static inline int sl_is_nan(uint32_t bits) {
    return (bits & 0x7fffffffu) > 0x7f800000u;
}
static inline uint32_t sl_stored_linux(uint32_t len) {
    return sl_is_zero(len) ? SL_ONE : len;
}
static inline uint32_t sl_stored_windows(uint32_t len) {
    return sl_is_zero(len) || sl_is_nan(len) ? SL_ONE : len;
}
#endif
