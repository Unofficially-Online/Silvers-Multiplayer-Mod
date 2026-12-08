# Exact reciprocal: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/exact_reciprocal.h`
(before the move `lockstep_exact_reciprocal.h`). Its site table: `exact_reciprocal_sites.h`. Newest last.

## 2026-10-29: RCPSS and RSQRTSS differ between CPU vendors

Simulation code in X4.exe (flight models, bullets, steering, pilots, splines) evaluates RCPSS and RSQRTSS:
approximate 1/x and 1/sqrt(x) whose bits only have an architectural error bound (1.5*2^-12). Intel and AMD CPUs
return different results, so Windows-to-Windows lockstep across vendors diverges (class A of the cross-platform
float inventory). Each such instruction is rewritten to exactly rounded IEEE arithmetic whose meaning does not
depend on the register allocation:
- `rcpss d, s` becomes `d[0] = 1.0f / s[0]` (DIVSS);
- `rsqrtss d, s` becomes `d[0] = 1.0f / sqrt(s[0])` (SQRTSS, then DIVSS);
- lanes 1-3 of d unchanged, flags untouched.
DIVSS and SQRTSS are correctly rounded under the thread's MXCSR on every x86-64 CPU, which makes the rewritten sites
vendor independent by construction. The trampolines contain nothing but moves, AND/OR masks, LEA RSP and the copied
neighbour instructions.

Each window of whole instructions is pinned by an FNV-1a 64 digest of its bytes. Its first five bytes become a jmp
rel32 to a trampoline (the rewritten instructions, the copied neighbours with RIP displacements adjusted, a jmp
back); the rest becomes int3. The trampoline keeps the value in a 16-byte stack slot below RSP (lea rsp; there is no
red zone on Windows; no flags change). Other modules' pins that cover a window keep passing: while a window is
patched, read_local, sample_read and hash_ok see its original bytes. Install and restore suspend every other thread
and refuse while one stands inside a window. Armed on the UI thread before the first admitted frame; the windows are
checked at gate ticks (stop reason 157) and restored at the stop.

The same day: one trampoline emitter for the Windows gate and the Linux preload
(`src/native/portable_math/exact_reciprocal_emit.h`).

## 2026-10-29: rcp(rsqrt(x)) chains become sqrt(x)

`rsqrtss d, s ... rcpss d, d` is the approximate length rcp(rsqrt(x)); it becomes `d[0] = sqrt(s[0])` (SQRTSS; the
RCPSS emits nothing). That holds whether the two instructions are adjacent or apart, when no instruction in between
touches d and no branch enters. sqrt(x) is what the Linux build computes where X4.exe has such a pair, so this also
serves Windows/Linux agreement; the Linux preload does the same. 526 such chains are in the table.

## 2026-10-31: chains into another register

MSVC also writes the pair as `rsqrtss r, s ... rcpss e, r`: it becomes `sqrtss r, s ... movss e, r; r[0] = 1/r[0]`
(e gets sqrt(s), r keeps 1/sqrt(s) exactly as a rewritten rsqrtss rounds it, so r needs no liveness proof).

## 2026-11-01: the sites the table never decoded and every leaf

A first pass added rcp(rsqrt) sites in leaf functions without unwind data that the generator had not reached (the box
radius writers behind the script properties size, safesize and speed); five such roots were listed by hand. A second pass
made the generator follow leaf functions and the switch arms of MSVC jump tables in general: all 1,335 instructions
reachable from the .pdata roots, in 859 windows (526 chains). A window starts at a rewritten instruction or, where an
inner boundary is referenced, ends with it (two windows). The generator's inventory lists none left.

Since the session defaults of the same day, the rewrite is on in every session (the old top comment's "default
off" dates from before).

## 2026-12-02: one gate for both X4 builds

A window's digest in the running build comes from the build table (`lockstep_build_table.h`): the 9.00 table's own
digest on 9.00, the build's proven digest otherwise, and 0 for a window that is not proven equivalent, so the feature
refuses on that build. tools/dev/x4_build_table.py proves each window and writes the digests.

## 2026-12-06: checked on check turns

The gate's heavy code checks were spread over check turns: the windows are compared once every 16 gate ticks with
checks (and on every tick after a failure), no longer on every tick.
