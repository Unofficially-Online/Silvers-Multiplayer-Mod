# Portable math: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/portable_math.h`
(before the move `lockstep_portable_math.h`). The library itself is `src/native/portable_math/portable_math.c`.
Newest last.

## 2026-10-29: the CRT's math depends on the CPU

X4.exe links the MSVC CRT statically. 14 of its math entries choose an FMA3 or an SSE2 body at run time
(`__use_fma3_lib` `0x38edec0`, set from CPUID by `__crt_init_fma3` `0x1a310b0`), so two Windows PCs with different
CPUs run different arithmetic from one binary (classes M and D of the cross-platform floating-point inventory).

This module sends the 26 transcendental CRT entries X4.exe calls, and the three compiler sin/cos helpers (which take
the place of the Linux build's sincos/sincosf), to `src/native/portable_math`, the library the Linux preload exports
for its 28 glibc imports. Every peer then computes the same bits on any x86-64 CPU. The CRT's internal log2f body
`0x1a10798` is reached only through the hooked entry `0x1a10928`. The exact CRT entries (fmod, fmodf, sqrt, sqrtf,
round, roundf) stay native.

Each entry's first five bytes become `jmp rel32` to a 16-byte stub (`jmp [rip]`, then the target) on a private
read-execute page within +-2 GB; the original body never runs again. The ABI is MS x64, xmm0 and xmm1 in, xmm0 out.
The helpers keep their lane ABI: `0x1750210` xmm0 = x gives [sin x, cos x] (the native helper leaves lanes 2-3
undefined; ours writes zeros), `0x1750253` xmm0 = a, xmm1 = b gives [sin a, cos a, sin b, cos b], `0x1b42f20` gives
binary64 [sin x, cos x]. No call site of any entry keeps a volatile register live across the call (all 1,796 direct
call and jump sites scanned), so the C replacements' ordinary clobbers are enough.

Pins: SHA-256 of every entry function (its .pdata range, or the leaf helper's own bytes), the known-answer digest of
the linked library, and every gate tick the five entry bytes and the stub page. Install and restore suspend every
other thread (NtGetNextThread, no heap use while suspended), require that none stands inside a five-byte window, and
then write the windows by compare-and-swap. Armed on the UI thread before the first admitted frame (in a boot: before
the snapshot load). Stop 156; 157 to 159 are the other floating-point modules. Restored at the stop.

## 2026-10-29: the freezer serves other modules

The same day the MXCSR module (fp_env) and the exact-reciprocal rewrite started to use this module's thread freezer
(`pmath_freeze` / `pmath_thaw` and the frozen thread list). Later modules that rewrite X4 code joined them; by
December about fifteen modules freeze through it.

## 2026-10-29: other modules see the original bytes

While an entry holds our jump, other modules reading it through `read_local`, `sample_read` or `hash_ok` see the
original bytes (`pmath_unpatch_copy`), so their pins over these functions (the world position RNG pins acosf, sinf
and `0x1750210`) pass in either arming order. This module reads its own sites raw.

## 2026-10-30: a plain read of the view flag

The original-byte view runs on every `read_local`, so the flag "an entry may hold our bytes" is read with a plain
volatile load instead of an interlocked operation.

## 2026-11-05: the aim-angle watch

A hot join diagnosis needed acosf's calls from the weapon shoot decision's aim angle (call at `0x8176dd`, return
`0x8176e2` in `0x816d20`): the step, the argument and the result. One actor's weapon checked its line of fire at tick
650 on the joiner only, after this angle came within the controller's cone (`+0x80`). The acosf replacement is a
watch wrapper that keeps those three for that one return address; the hot join watch's dumps print them
(`JOIN_WATCHACOS`).

## 2026-12-02: one gate for both X4 builds

Every entry and the watched return address map to the hotfix build through the build table (`X4P`).

## 2026-12-04: code pages keep the right to run

The freezer takes the page-protection lock (code_protect) before its first suspend and leaves it at the thaw, so no
suspended thread holds that lock while the freezing thread writes code.
