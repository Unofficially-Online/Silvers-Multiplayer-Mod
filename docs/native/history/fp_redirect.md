# FP redirect: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/fp_redirect.h`
(before the move `lockstep_fp_redirect.h`), shared by both gates. Windows part: `fp_redirect_win.h`; Linux part:
`linux/gate_fp_redirect.h`. Newest last.

## 2026-10-30: the flight parameter refresh, recomputed next to native (Option B, slice 1)

The method ("recompute after native on both platforms", Option B of the Linux port plan): the native refresh
(Windows 0xea1e80, Linux 0x14378c0; arguments owner, slot, flag) runs unchanged with all its traversal and side
effects. This module captures the inputs of three of its float outputs on the way, and after it returns recomputes
them from those inputs in one strict C source (no fast-math, no contraction, the order written in the code) and
compares them with what native wrote:
- slot+0x24 = 1 / comp[A], with comp[A] = comp+0x5d4 on Linux, comp+0x5f4 on Windows;
- slot+0x4 = G4, the engine getter's result (Linux 0x15d1770, Windows 0x5f91b0);
- slot+0x0 = G0 * L(x0, x1, 100, 1, x, 1e-5), G0 from Linux 0x15d18a0 / Windows 0x5f9340; x0 = 1/comp[B],
  x1 = 1/comp[A], x = max(x0, min(x1, w)), w = lane 2 of the owner's query vector at time t;
- L(x0, x1, a, b, x, eps) = |x0-x1| < eps ? (b+a)/2 : x0 >= x ? a : x >= x1 ? b : ((x-x0)*(b-a))/(x1-x0) + a.
On one branch native then multiplies +0x4 and +0x0 by M(flag, a, b, c) (Linux 0x1429e80, Windows 0xea3dc0):
d = b-a; |d| < 1e-4 ? 1 : r = ((c-a)+(c-a))/d, r = r < 0 ? 0 : r, flag ? (1 < r ? 1 : r) : r, with a, b = slot+0x2c,
slot+0x24 for +0x4 and the reverse for +0x0. That branch reads slot+0x24, a value this method recomputes, before any
overwrite: it is counted (m_branch), and its M is compared on its own. So is the +0x8/+0xc branch, which also reads
+0x24 (v8_branch: +0x8 or +0xc is no longer 400 after native).

The constants, as bits: 1.0 (Linux 0x2e24600, Windows 0x2cbe5d4), 100.0 (Linux 0x2d5f3b4; Windows folds a = 100,
a-b = 99), 1e-5 (Linux 0x2e2716c, Windows 0x2cbe088), 0.5 (Linux 0x2def394; Windows folds (a+b)/2 = 50.5), 1e-4
(Linux 0x2d1c600, Windows 0x2cbe0ac).

Hooks: the getter and M calls inside the refresh (rel32 call sites), and its two ends: on Linux its prologue, on
Windows its G4 call (the first thing on the path with the getters) and a detour on the common tail every exit
passes. No caller is patched: other modules pin the callers' code. The getter hooks see comp, the ship (o20) and the
buffer the refresh passes; w and its 16-byte vector lie at a fixed distance below that buffer in the refresh's frame.
The M hooks read the slot's +0x4 / +0x0 before native multiplies them (the "pre" values). A per-thread context,
keyed by the thread id in a fixed table, carries all of it from the hooks to the compare.

Fields compared, each with the calls compared, the calls whose bits differ and the largest ulp distance: f0 and f4
(ours against native before the M branch), f24, m (per M call), f0_out and f4_out (ours, times our M when the branch
ran, against what native left in the slot). FP_REDIRECT_ROW lines for watched saved IDs (the load as tick 0, then
ticks 1..N) give every input's bits and both results, so two platforms' rows show which input differs. The row and
status code is shared by both platforms.

## 2026-10-30: compare in the load too

The comparison runs from arming on, the snapshot load included: in the census fixture the full refreshes run in the
load and the admitted ticks take only the flag path (measured: 20,130 calls, 98 of them in ticks 1-5, none with the
getters). The load's calls are kept unkeyed and keyed after admission, when the saved identities are sealed.

## 2026-10-30: hit counters and the refresh's first call

Every stub's entries are counted before anything else, so a hook that never fires shows as 0. The refresh's first
call (Linux 0x148cb50, Windows 0x6dc610) runs on every path, the flag path included: counted by flag, and for watched
ships the slot's two windows (+0x0..+0x30 and +0x100..+0x130) before and after it. An earlier run had shown that the getter path
never ran in the fixture, so +0x0/+0x4/+0x24 are written elsewhere; these rows show whether here.

## 2026-10-30: the first call's +0x0..+0xc

The first call (Linux 0x148cb50 at 0x148d81a..0x148d8cb, Windows 0x6dc610 at 0x6dcceb..0x6dcd94), on its path with
d > 1e-5, after Linux 0x18a15f0 / Windows 0x3dc040 has filled v (8 floats): new = max(K, |v_lane|) / d; slot+i =
new > slot+i ? new : slot+i; lanes +0x0 v2, +0x4 v2, +0x8 v0, +0xc v1. d is a virtual of the ship (Linux +0x1eb8,
Windows +0x1e28), times a table float on the branch that first calls the writer (the 'mulps' branch, which also
scales +0x0..+0xc). K: Linux [[0x3db83c8]+0x318], Windows [[0x6cf1538]+0x300]. Windows computes max(K, |v|) * (1/d)
(divss 1.0/d at 0x6dcd14, then mulss): a reciprocal Linux does not take, the source of the measured one-ulp split. Ours
divides, as Linux.

## 2026-10-30: the writer of +0x0..+0xc, shadowed and then redirected

The writer (Linux 0x14811c0, Windows 0x6db200; o20, D, A, slot) is called by the first call on the watched ships'
path (Linux 0x148cd5e, Windows 0x6dcaaf, right after the ship's defaults struct is copied into the slot) and on its
'mulps' branch (Linux 0x148d94e, Windows 0x6dcbda). Its +0x0..+0xc as the slot holds them when it returns, in Linux
offsets (Windows: D and the data multipliers 0x10 lower, the virtuals 0x90 lower, the table's fields as listed):
- all four |A+0x0..+0xc| < 1e-4: q_i = K;
- else s = D914*T4fd0; den = ((D914*r78) + (s < r80 ? s : r80)) + (s < r88 ? s : r88); q0 = (a0/den)*D918;
  q1 = (a1/den)*D91c; q2 = ((a2/den)*D920)*p; q3 = ((a3/den)*D924)*p; p = [[o20+0x398]+0x50]; without that pointer
  q2 takes no multiply and q3 one by 1.0;
- then (Linux 0x1481050 / Windows 0x6db600) q_i *= D998+4i; (Linux 0x1481150 / Windows inline) x = q0*T330 > K ?
  q0*T330 : K; q2 = x < q2 ? x : q2; q3 likewise.
r78..r98 are the ship's virtuals +0x2078..+0x2098 (no arguments; Windows +0x1fe8..+0x2008). T is Linux [0x3db83c8]
(+0x4fd0, K +0x318, +0x330), Windows [0x6cf1538] (+0x5050, K +0x300, +0x318). Windows computes inv = 1.0/den once
(0x6db3e3) and q0 = (inv*a0)*D918, q1 = (inv*a1)*D91c, q2 = (p*D920)*(inv*a2), q3 = (p*D924)*(inv*a3): the reciprocal
rewrite (and, for q2/q3, a reassociation) behind the one-ulp split of all four. Every other output of the writer is
computed in the same order on both. Ours is Linux's order.

The five virtuals are called again after native returned: in the large ship vtables they are getters (Linux 0x10e7ba0
returns 1.0, 0x1089fa0 0.0, 0x1168e90 a field, 0x1173210 a field it computes once and caches), so the call changes
nothing and native has already run them.

'redirect' then replaces native's +0x0..+0xc with ours right after the writer, before the first call copies them
(+0x10c, +0x11c) or scales them; on Linux ours equals native (its own order), on Windows it is Linux's value. Inputs
that cannot be read in redirect mode are a failure that stops the session: the platforms would part there. 'writer'
redirects only the writer and shadows everything else.

## 2026-10-31: the spline segment length where Windows inlines Set

BezierSpline::Set's length, where Windows inlines it in the composite builders 0x857960 and 0x31c640 (the spline
length module). The platform hooks the block's multiply by 0.5 and hands over the segment record (control points at
+0x60..+0x90, stored by then; length at +0x18) and the block's value; this module owns the store. Off or not
comparing: the block's own value (0 or NaN becomes 1.0). 'shadow': the same, ours compared (len). 'redirect': the
canonical length with Linux's rule (0 becomes 1.0), counted in len_written where the stored bits change.

## 2026-10-31: the Bezier handle length

Where the caller left it 0, the same builders form the handle length as a third of the segment's chord d: Windows
d * 0.333333343f, Linux d / 3.0f. 'redirect' returns d/3.0f.

## 2026-10-31: the PointGuard formation angle

The angle of a PointGuard formation slot (PointGuardFormationShape vtable slot 6: Windows 0xe9c380, Linux 0x13ccca0)
places a wingman on a half circle around the leader: a = rem * pi / (m+1), with rem = member index % (m+1) and m =
min(wingmen, the shape's per-ring count). Its sine and cosine scale the shape's radius into the offset that
Formation::GetTargetPositionForWingMan (Windows 0xe99d70, Linux 0x1e592d0) turns into the flight model's target.
Linux divides first and doubles: t = rem / ((m+1) + (m+1)), then the circle point (0x1a47f30) takes t * 6.28318548f.
Windows inlines it as rem * (3.14159274f / (m+1)): another rounding, one ulp of the angle in about a quarter of the
(m+1, rem) pairs up to 32, which moves the target by a fraction of an ulp and now and then flips the last bit of a
world coordinate. rem and m+1 arrive as floats both platforms convert identically.

## 2026-10-31: the highways' spline data

BezierSpline::ComputeLength(n) stores the arc length at the segment's +8; Windows takes u = i*(1/n), Linux i/n. The
platform calls this module after native with the segment (coefficients at +0x10..+0x3f) and n; 'redirect' stores
ours and the composite then sums and knots ours. The AffineSpline constructor's knot weight: Windows (2/sum)*dp, ours
dp/(sum*0.5), with sum = sqrt(s_i) + sqrt(s_i-1) and dp = p_i - p_i-1.

## 2026-10-31: the Linear step's velocity

The Linear flight model step's velocity store (Windows 0xeb27c0, Linux 0x13ed050), on its branch with the model's
flag set (Windows [model+0x95], Linux +0x85): the written pathing bank's vector4 = the speed s along the bank's
rotation rows r0..r2 (+0x10, +0x20, +0x30). Linux (0x13ee864..0x13ee893) forms the whole product
v = (r0*0 + 0*r1) + (s,s,s,0)*r2 (mulps, mulps, addps, mulps, addps; lane by lane); Windows (0xeb32fd..0xeb3314) only
the last term. For any s other than +-0 both are the same bits (adding the two zero products to a nonzero value is
exact); for s = +0 (a ship at rest, its speed clamped to +0 by maxss) Windows stores -0 in every lane where r2 is
negative, Linux +0 unless all three products are -0. Positions do not move (p + -0*dt = p), but the bank's bits do:
a container wingman waiting with forcerotation differed from tick 2 in motion.bank0.vector4.x only, for as long as it
stood. Ours is Linux's order.

## 2026-11-01: the Linear step's facing factor

m is the largest of the three angles between the ship's heading and its target (Windows [model+0x98], Linux +0x88,
stored just before). For m <= pi/2 the model's +0x9c (Linux +0x8c) = 1 - m/(pi/2), which the next step's speed takes
(Windows 0xeb2dfb mulss) and which, below 0.5, is blended toward 0.5 with the same operations on both. Linux divides
(0x13ee1ac divss by 1.57079637f, 0x13ee1bc subss from 1.0); Windows multiplies by the rounded reciprocal (0xeb3a91
mulss by 0.636619747f, 0xeb3a9d subss from xmm13 = 1.0): another rounding, the last bit of the factor in about a tenth
of the angles (a Kha'ak patrol leader at tick 43: +0x9c 0.712334692 against 0.712334633 from equal inputs, its
velocity one tick later). Ours is Linux's order.

## 2026-11-01: the GetSafePos solver on one implementation

The GetSafePos solver (Windows 0x14e4320, Linux 0x1a4b9f0) runs as one portable implementation (the safe position
module) on both executables. Its entry jumps to the platform hook, or, with the step chain's capture on, that
capture's entry hook routes the call here. Each call with a box list runs both: 'redirect' runs native on a copy of
the boxes and the point and ours on the game's, 'shadow' the reverse; the points and the box order are compared
(sp = max_ulp:differing:compared, sp_order). A move direction (not reimplemented) runs native alone (sp_move). Linux
calls with its x flag 0, which Windows does not have, count in sp_x0 (ours follows Windows). A box's bytes
+0x24..+0x2f are padding the Linux swap leaves, so the order compare skips them. The arm requires the portable math's
known answers and the solver's own (lockstep_safe_pos.h compiled as written).

## 2026-11-01: the drone factors at their native instructions

The four factors of get_attackstrength's drone path that the two compilers round differently (drone_factors.h) are
put in place at their native instructions on both executables. Each site is the native instruction(s) that compute
one factor (the native op) plus, on Linux, the next instruction when the five bytes of a jmp reach into it (the
tail). Its first five bytes become a jmp to the site's stub on the fp redirect page (Windows: its page; Linux: the
thunk page):
- +0x00 lea rsp,[rsp-0x80] (Linux's red zone); push site; call [+0x58] to the platform's common entry;
- +0x0d lea rsp,[rsp+0x88]; the tail (as the executable holds it); jmp [+0x60] to the instruction after the site;
- +0x24 the native op (its RIP operands read the copies at +0x4c/+0x50 of the image's constants, which are pinned);
  movss [r11+0x74],out (Linux's threshold: also a movups of the second register it writes); ret.
The common entry saves rax, rcx, rdx, rsi, rdi, r8-r11 and xmm0-15 in a 16-aligned frame, runs the native op on the
live registers (they still hold the inputs; its result lands in the frame), calls `fdr_seen(site, frame)` and loads
every register back, the result register as `fdr_seen` left it: native in 'shadow', ours in 'redirect'. So exactly
one register changes, by the factor's value. The flags the stub changes are dead at every site: each back address is
followed by a comiss before any branch. Every pass runs the native instruction and ours on the same inputs and
compares them (dr = max_ulp:differing:compared, per site).

Registers at the sites: Windows 0x4f1eb0: the spread s in xmm1 (0x4f20e8..0x4f20fc), the time loss p in xmm6
(0x4f248e) with 100 - p in xmm0, the rolled x in xmm0 (0x4f251b) with 100 - x in xmm1, p16 in xmm1 (movaps
xmm1,xmm14 at 0x4f2774) with 250 in xmm2. Linux 0x1ded490: s in xmm7 (0x1dedf95), the time loss in xmm1 with 100 - p
in xmm0 and 100 in xmm6 (0x1dee21d), x in xmm1 (0x1dedaf4) likewise, p16 at [rsp+0x4c] (stored at 0x1ded501) with
p16 - 250 in xmm7 and 0 in xmm1 (0x1dee2bd, 0x1dee2ab). The Linux time and roll sites' jmp reaches into mulss
xmm0,[rsp+0x48]: their tail.

## 2026-11-08: on in mixed Windows/Linux play

The session default stays excluded (the people stack does not run on the Linux gate yet), but
`tools/build_play_overlay.py --mixed-platform` sets the fp redirect, its solver and its drones to 'redirect' (and 3
row ticks) in every mixed Windows/Linux play session.

## 2026-12-02: one gate for both X4 builds

The drone sites' original bytes come through the build map (`X4EXPECT`): a RIP-relative operand moves between
builds.
