# Spline length: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/spline_length.h`
(before the move `lockstep_spline_length.h`). Shared by the Windows gate (fp_redirect, its Windows entries in
fp_redirect_win.h) and the Linux gate (linux/gate_fp_redirect.h includes fp_redirect). Newest last.

## 2026-10-31: the segment length estimate of BezierSpline::Set

Set (Windows `0x14e4890`, Linux `0x1a45a80`) stores the control points P0..P3 and estimates the segment's length as
`len = (((|P1-P0| + |P2-P1|) + |P3-P2|) + |P3-P0|) * 0.5`, with `|v| = sqrt(v0*v0 + (v1*v1 + v2*v2))`, the difference
taken lane by lane in single precision (lane 3 unused). X4 writes each square root as rcp(rsqrt(x)); the
exact-reciprocal rewrite makes that sqrt(x) on both platforms, Linux's copied chains included.

Windows' composite-spline builders (`0x857960`, `0x31c640`) inline Set and sum pairwise,
`((|P2-P1| + |P1-P0|) + (|P3-P0| + |P3-P2|)) * 0.5`: the same terms, another rounding. Ours is the source's
left-to-right order with an exact square root. The pairwise form is kept for the tests.

The stored length is then 1.0 where len compares equal to 0. Linux (ucomiss, then jp over a cmove) keeps a NaN;
Windows' inlined tail (ucomiss, then jne over a store of 1.0) also turns a NaN into 1.0. Both rules are here.

## 2026-10-31: the Bezier handle length

Where the caller left a handle 0, the same builders take a third of the segment's chord d. Linux (`0x1151760` and
every Set caller that forms handles) divides, `d / 3.0f`; Windows' builders (`0x857d19`, `0x857df0`, `0x31c9a9`,
`0x31ca80`) multiply by the rounded reciprocal from a register, `d * 0.333333343f`. That is another rounding, which
now and then moves P1 = P0 + s*T0 (or P2 = P3 - s*T1) by one ulp of the absolute coordinate. Ours is Linux's.

## 2026-10-31: the arc length and the knot weights

BezierSpline::ComputeLength(n) (Windows `0x14e4f20`, the BezierSpline vtable's `+0x28`; Linux `0x1a37520`, `+0x30`)
stores the segment's arc length as n chords at the segment's `+8`, over Set's estimate. The highway splines'
composite ComputeLength(100) (Windows `0x97267a`, called by Highway::SetSpline `0x5f8e80` during the load) and a path
builder's ComputeLength(10) (Windows `0x896642`) call it. With the coefficients A, B, C at `+0x10`, `+0x20`, `+0x30`
(cubic, quadratic, linear; 16 bytes each, lanes 0-2 used):
`len = 0; for i < n: len = |D(u_i, u_i+1)| + len`, `D(a,b) = ((a-b)*C + (a*a-b*b)*B) + (a*(a*a)-b*(b*b))*A` per lane.
Linux takes `u_i = i/n`; Windows `u_i = i*(1/n)`, one more rounding (equal when n is a power of two). That moves a
highway segment's length by an ulp or two, and then the composite's total and knots, the affine map and the highway's
speeds. Ours is Linux's.

AffineSpline<3>'s constructor (Windows `0x65a580`, Linux `0x15fc9e0`) weighs each knot pair i of the composite
(position p, speed s) by `q_i = (p_i - p_i-1) / ((sqrt(s_i) + sqrt(s_i-1)) * 0.5)`; Linux (`0x15fcae4`) rounds
2*dp/sum once. Then `total += q_i`, `knot_i = q_i + knot_i-1`, and every knot is divided by the total. Windows forms
`(2.0 / sum) * dp` (divss at `0x65a66e`, mulss at `0x65a672`): another rounding, in about a fifth of the pairs whose
sum is not a power of two. sum and dp arrive as both platforms compute them (sqrtss, addss, subss).
