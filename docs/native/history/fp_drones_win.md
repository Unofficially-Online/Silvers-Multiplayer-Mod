# FP drones on Windows: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/fp_drones_win.h`
(before the move `lockstep_fp_drones_win.h`). Newest last.

## 2026-11-01: the four sites in the drone path

The drone factors (drone_factors.h) are put in place at four sites of the drone path 0x4f1eb0: 0x4f2100 (spread),
0x4f24c1 (time), 0x4f252b (roll), 0x4f2778 (miss). Each site's first five bytes become a jmp rel32 to its stub on
the fp redirect page. Each patch lies in one aligned 16-byte block, so it is written in one compare-and-swap.

No branch lands inside the bytes a jmp covers or skips: checked over the function, whose branches are all direct,
and no e8/e9 of the image lands there. The flags are dead at every back address: 0x4f2108 comiss; 0x4f24c6 mulss,
mulss, jmp 0x4f24e4 comiss; 0x4f2530 mulss, mulss, movss, comiss; 0x4f2784 comiss.

Pins, through the original-byte view: the drone function's 0xd5d bytes (the attack capture's pin of the same
range), each site's bytes raw, and the two constants its native ops read (1/pi at 0x2cbe394, 0.3/750 at 0x2cbe0b8).
The view shows the original bytes over our jmps, so the attack capture's pins keep passing in either arming order.

The common entry `fdr_common_w` is written in assembly with SEH unwind directives (push rbp, set frame), so a stack
walk or an exception passes through it. It saves every register in a 16-aligned frame, runs the copied native
instruction on the live registers, calls `fdr_seen` and loads every register back, the result register as
`fdr_seen` left it.

## 2026-12-02: one gate for both X4 builds

The sites' original bytes come through the build map (`FDR_ORIG` = `X4EXPECT`), and each RIP-relative operand is
followed with the running build's own displacement before its constant is checked. The arm dry-run covers the
drone sites per build.
