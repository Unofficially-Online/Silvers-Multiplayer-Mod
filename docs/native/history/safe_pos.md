# Safe position solver: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/safe_pos.h` (before
the move `lockstep_safe_pos.h`). Compiled into both gates through fp_redirect. Newest last.

## 2026-11-01: one portable solver for both executables

Zone::GetSafePos and the sector's (Windows `0x835b80` / `0x786d10`, Linux `0x1155360` / `0x1d36d90`) push a random
point out of the zone's collision boxes with a solver (Windows `0x14e4320`, Linux `0x1a4b9f0`). The two compilers built
it from the same algorithm with different floating-point association, so the same inputs give results 1-2 ulp apart,
and the AI's positions drift from there. Both executables' own bytes were read offline and replayed under emulation on
captured solver inputs (the emulation reproduces the live bits). The first difference is in the push-out:
- the probe segment's length 2|c| + 2R + 2r is `((|c| + R) + R) + ((r + r) + |c|)` on Windows and
  `((|c| + R) + r) * 2` on Linux;
- the slab test's parameters are `(bound - p) * (1/d)` on Windows and `(bound - p) / d` on Linux.

This file is the solver once, in the order Windows evaluates it, with the exact-reciprocal table armed (every
rcp(rsqrt(x)) of it is sqrt(x); the lone rsqrt is 1/sqrt(x) exactly rounded). So the Windows results stay what they
were and Linux takes them over; both executables' entries jump here. Strict IEEE single precision: no fast-math, no
contraction, every sum in the order written; sinf, cosf and atan2f are the portable library's (the same ones the
portable math redirect gives both executables).

The algorithm (Windows `0x14e4320` and its callees, our reading):
- Boxes are 0x70 bytes: `+0` half size, `+0x10` centre, `+0x20` radius, `+0x30` position, `+0x40` / `+0x50` / `+0x60`
  rotation rows.
- world := empty (half 0, centre 0, radius 0); p0 := *p.
- Repeat: q := *p; for each box i of the first n: local := R^T (q - pos), the rows taken as columns. When local lies
  strictly inside the box's centre +- half widened by the radius r on all three axes, the box is absorbed:
  - while |world.radius| < 1e-4, world := the box's world-space bounds (an identity shortcut; else the 8 corners
    through the 4x4 with a divide by w: `0x14e1ad0` / `0x14e17d0`); else world := world united with the box's corners
    through its transform (`0x14e1bd0`);
  - *p := 0 + p0; then either the large-box push (world.radius > a9 > 0: along the axis of least penetration, y only
    when allowed) or the push-out (`0x14e2040`): when p0 lies inside world +- r, cast the segment
    p0 + normalize(dir) * L from inside world widened by 1.01 r and take its exit (`0x14e26b0`); when |a5| >= 1e-4
    also try the directions at pitch and yaw +- a5 (yaw always, pitch when y is allowed) and keep the exit closest to
    the origin;
  - *p := result - 0; swap box i with box n-1, n -= 1, start over.
- Stop when a pass absorbs nothing.
- A move direction (Windows' eighth argument, Linux's r9) adds a swept-time factor per box (`0x14e3980` and two
  helpers). That path is not reimplemented: the solver returns "native" and the caller runs X4's (counted). Linux's
  extra x flag (ecx; Windows has none and always tries the yaw pair) is ignored, counted when 0.
- Comparisons keep the branch sense of the native comiss/ucomiss tests: an unordered compare goes where native goes.
  min and max are the SSE forms (`a < b ? a : b`, `a > b ? a : b`).

Known answers: two synthetic scenes of our own; the expected points and box orders are what Windows' solver gives with
the exact-reciprocal table armed, replayed offline. (a) Three boxes, the rotated ones merged into the first, the
push-out with the angle search over yaw and pitch (Linux's segment length or slab division would change its bits).
(b) Three boxes, the large-box push along x. The self test is true when this build reproduces both: no contraction,
no reassociation, the portable sinf, cosf and atan2f. fp_redirect runs it when its solver hook arms.
