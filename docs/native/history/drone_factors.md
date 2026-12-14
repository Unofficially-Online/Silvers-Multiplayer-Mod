# Drone factors: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/drone_factors.h`
(before the move `lockstep_drone_factors.h`). Newest last.

## 2026-11-01: four factors the two compilers round differently

get_attackstrength (Windows 0x4f43d0, Linux 0x1d1b9d0) adds every drone's damage (Windows 0x4f1eb0, Linux
0x1ded490): per drone the weapon damage (0xf1140 / 0xf05ff0) times a float factor f, then the damage add. f starts
as a global factor and is scaled by percentages the drone path rolls. MSVC turned each "/ 100" of the source into
"* 0.01f" and one "/ pi" into "* (1/pi)"; GCC kept the divisions. The binary32 results differ in about a quarter of
the cases (both executables' own bytes, 3000 random inputs per site).

Found live with the attack capture (Windows against Linux, tick 546, a Xenon corvette's shield): the first
drone's f was 0x3f5b5eea on Windows and 0x3f5b5eeb on Linux from equal inputs, so its damage was 146.48154654384803
against 146.4815567326765, the call's result 290.3193773927377 against 290.31938758156616, and the float the apply
takes 0x439128e1 against 0x439128e2: the shield split of tick 546.

Read on both instruction streams, the drone path's arithmetic is the same except at four places:
- spread: the drones' spread s = ((r + m) * 0.5) * p15 (r a draw below m, the attacker's larger extent). Windows
  s * 0x3ea2f983 (0x4f2100), Linux s / 0x40490fdb (pi, 0x1dedf9a). It sets the loss percentage the roll draws from.
- time: the percentage p lost to the time limit: f *= ((100 - p) * 0.01f) * f1 (Windows 0x4f24c1, the multiply by
  xmm8 = 0x3c23d70a), Linux ((100 - p) / 100) * f1 (0x1dee22a).
- roll: the rolled loss x = (draw + q) * 0.5 below the percentage q: f *= ((100 - x) * 0.01f) * f1 (Windows
  0x4f252b), Linux (100 - x) / 100 (0x1dedb03). Tick 546: x = 0x40992f02, 0x3f73becc against 0x3f73becd.
- miss: the threshold a draw must beat for a counted drone between 250 and 1000 of p16: Windows (p16 - 250) *
  0x39d1b718 (0x4f2778), Linux 0 + (0x3e99999a * (p16 - 250)) / 750 (0x1dee2c1, a lerp GCC inlined).

The rest (the draws, the clamps, the lerps GCC calls at 0x1a48040 where MSVC inlines them, tanf through the portable
math, the damage scale and add) gives the same bits on both. This file is the four results in Windows' order;
'redirect' puts them in place of each native result on both executables.

The constants are the bits the Windows image holds: 0.01f = 0x3c23d70a at 0x2cbe1a4, 1/pi = 0x3ea2f983 at 0x2cbe394,
0.3/750 rounded = 0x39d1b718 at 0x2cbe0b8, and 0.3 = 0x3e99999a. The miss threshold is 0 up to 250, 0.3 from 1000
and linear between (Windows 0x4f274c..0x4f2784); an unordered p16 takes the 0 branch, as the native ja does.

The build must be strict IEEE single precision: no fast-math, no contraction (a contracted multiply-add would round
once), FLT_EVAL_METHOD 0, no FMA target. The header stops the build otherwise.

Known answers, each one that Linux's order gets wrong by an ulp: the tick-546 roll (x = 0x40992f02: Windows
0x3f73becc, Linux 0x3f73becd), a time percentage of 33.3 (0x3f2ac082 / 0x3f2ac083), the spread of 3 (0x3f747644 /
0x3f747645), the threshold at 400 and 600 (0x3d75c290 / 0x3d75c28f, 0x3e0f5c29 / 0x3e0f5c2a), plus the threshold's
ends. The inputs pass through a volatile, so the compiler's own constant folding is not what is tested. The tick-546
drone: f = 0.9 * (keep(x) * 1.0) = 0x3f5b5eea (Linux 0x3f5b5eeb).
