/* Portable rotation: sine, cosine and the rotation rows of a saved Euler angle, in integer arithmetic.
 * Windows and Linux X4 compute these with other sine code, so one save loads different bits on each.
 * Every number is a single-precision bit pattern; no float operation or libm, so every PC gets the same bits.
 * Turn on: nothing of its own; only the Euler import (rotation_win) calls it, and no session arms that today.
 * Limits: plain decimals only; a refusal leaves outputs untouched; correct rounding is sampled, not proven.
 * History: docs/native/history/portable_rotation.md */
#ifndef X4_PORTABLE_ROTATION_H
#define X4_PORTABLE_ROTATION_H
/* Entry points (the implementation is portable_rotation.c, its own translation unit).
 *   x4rot_offset(orientation, angles, out)  rotation_evaluate (rotation_win.h): one saved rotation's rows
 *   x4rot_decimal, _add, _multiply,         the steps of x4rot_offset; also called by the tests and the
 *   _sincos, _basis                         C checker (tools/dev/check_portable_rotation_c.py)
 *   x4rot_half_pi_words(out)                the C checker only
 * The x4rot_ names are the checker's ABI: it binds them by name. */
#include <stddef.h>
#include <stdint.h>

/* ---- Results and input ---- */

enum x4rot_result {
    X4ROT_OK = 0,
    X4ROT_KEEP_NATIVE = 1,
    X4ROT_UNSUPPORTED = -1,
    X4ROT_OVERFLOW = -2,
    X4ROT_CAPACITY = -3
};
enum x4rot_orientation {
    X4ROT_ABSENT = 0,
    X4ROT_EULER = 1
};
struct x4rot_attribute {
    const char *text;
    size_t length;
    unsigned present;
};

/* ---- Functions ---- */

/* Limits:  outputs are unchanged on any result other than OK
 *          the caller owns every buffer; text is read by its length, with no NUL scan
 *          a missing attribute is {NULL, 0, 0}; an explicit empty one is distinct, and both read as +0
 *          invalid, non-finite or overflowing input never falls back to X4's result */
int x4rot_decimal(const char *text, size_t length, uint32_t *out);
int x4rot_add(uint32_t left, uint32_t right, uint32_t *out);
int x4rot_multiply(uint32_t left, uint32_t right, uint32_t *out);
int x4rot_sincos(uint32_t radians, uint32_t out[2]);
int x4rot_basis(const uint32_t radians[3], uint32_t out[9]);
int x4rot_offset(unsigned orientation, const struct x4rot_attribute angles[3], uint32_t out[9]);
/* pi/2 as generated words; the checker compares them with the Python reference. */
void x4rot_half_pi_words(uint32_t out[13]);
#endif
