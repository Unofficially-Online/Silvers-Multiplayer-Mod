# Portable rotation: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/portable_rotation.h`
and `.c` (before the move `portable_rotation.h` / `.c`, same names). Newest last.

## 2026-10-27: why neither native sine can be the answer

The first mixed Windows/Linux baseline reached frame zero on both 9.00 executables, and the only differences were
five rotation coefficients in each of the two navigation banks of twelve fixture ships (120 values). Running both
executables' own import instructions offline reproduced all 432 observed coefficients, so every difference comes from
the saved Euler import.

Both builds read the saved degrees (yaw +90 and -90 here) exactly and multiply by the same binary32 pi/180
(`0x3c8efa35`), so the radians are equal (`0x3fc90fdb`, `0xbfc90fdb`). Then:
- Windows' rotation reader (`0x49cbb0`) inlines the matrix and calls the packed sine helper `0x1750253` (at
  `0x49cc40`). The helper adds a binary32 pi/2 to the cosine lanes and evaluates sine: cos(+pi/2) becomes
  sin(binary32 pi), cos(-pi/2) becomes sin(+0), and sin(pi/2) gives `0x3f7fffff`. Windows' standalone transform
  builder `0x34bff0` uses the same helpers with another argument order.
- Linux's reader (`0x1e02200`) calls sincosf for roll, yaw and pitch.
For yaw +-90 Linux gives cosine `0xb33bbd2e` for either sign; Windows gives `0xb3bbbd2e` for +90 and +0 for -90. The
binary32 products of the matrix then differ by one or two ulp.

## 2026-10-27: an integer port of the Python reference

The rows are computed from scratch, with integers only, as `tools/dev/portable_rotation_reference.py` defines them:
- Sine and cosine: the angle is reduced by pi/2 with a rounded integer quotient to a residual of at most pi/4, then
  Taylor series in 384-bit fixed point, each term rounded half to even, at most 128 terms (a refusal guard, not a
  convergence guess). The quadrant swaps and negates; the result is rounded once to binary32, subnormals included.
- pi/2 comes from Machin's formula in the reference (`half_pi()`), never from an engine or libm table. The C file holds
  its 13 words, and `x4rot_half_pi_words` exports them so the checker compares them with the reference.
- Decimal text: a plain grammar only (optional minus, digits, one point; no exponent, whitespace, plus sign, NaN or
  infinity), at most 256 characters. The exact rational is rounded once to nearest even; overflow is refused; a
  negative zero stays negative. This rule is our own, distinct from both native parsers.
- Degrees to radians: one binary32 multiply by `0x3c8efa35`. A missing or empty attribute is +0.
- Big integers have 40 limbs of 32 bits (1280 bits). The largest intermediate is a series term times the residual
  squared, at most 1152 bits; decimal scaling needs at most 1000 bits. Every step checks capacity and refuses rather
  than truncates.
- No float, double, libm, allocation or mutable global. The result does not depend on compiler floating-point code
  generation, the rounding mode or flush-to-zero: the environment test runs every rounding mode with flush-to-zero
  and denormals-are-zero on and off, and the checker builds the file at -O0, -O2 and -O3 with fast-math and compares
  every word with the Python contract.
- Correct rounding of every possible input is not established; the tests sample.

The API contract: outputs are unchanged on any result other than OK; the caller owns every buffer; text is read by
length, without a NUL scan; a missing attribute is `{NULL, 0, 0}`, and an explicit empty one is distinct but also +0;
invalid, non-finite or overflowing input never falls back to the native result.

## 2026-11-06: the reports removed

The port of the X4-Online main line removed the rotation reports and the Euler capability tooling. The reference
(`portable_rotation_reference.py`), the oracle check (`check_portable_rotation.py`) and the C check
(`check_portable_rotation_c.py`) stayed. `test_portable_rotation.c` (a vector-file runner) is built by no tool.
