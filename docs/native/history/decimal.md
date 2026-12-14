# Decimal: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/decimal.h` (before
the move `lockstep_decimal.h`). Newest last.

## 2026-10-29: one correctly rounded reader for saved values

X4 reads the numbers of a save (and other `;`-separated value lists) with one reader in two forms: X4.exe `0x14c3090`
(binary64) and `0x14c2bd0` (binary32, the binary64 result narrowed); Linux X4 `0x1a3b1a0` / `0x1a3ac40`. Both
accumulate the digits in binary64, but Windows scales the fraction digits with `*= 0.1` and the CRT's pow, Linux with
`/= 10` and glibc's pow. So a saved value can load with different bits: 2,262 of 38,448 saved AI times differed by
one ulp (class P of the cross-platform floating-point inventory).

Both entries now go to `src/native/portable_math/portable_decimal.c`, which reads the same syntax and rounds the
decimal value correctly once, with integer arithmetic. The Linux preload replaces the Linux pair the same way
(`X4MP_PORTABLE_DECIMAL=1`), so both builds read the same bits.

The Windows forms are the engine's general reader specialised for separator `;`, without the end and error outputs.
Their fallback value is the fifth argument, on the stack; rdx, r8 and r9 are unused. All 319 call sites were
scanned: none keeps a volatile register live across the call, so the C replacements' ordinary clobbers are enough.

Each entry's first five bytes become `jmp rel32` to a 16-byte stub (`jmp [rip]`, then the target) on a private page
within reach, written with every other thread suspended and none inside the five-byte window. Pins: SHA-256 of both
readers; every gate tick the entry bytes and the stubs are checked (stop 159). Armed before the snapshot load,
restored at the stop.

## 2026-10-29: other modules see the original bytes

While an entry holds our jump, other modules reading it through `read_local`, `sample_read` or `hash_ok` see the
original bytes (`pdec_unpatch_copy`, called from the gate's patch view). `native_gate_world_wait` and
`native_gate_ai_wait_rng` pin `0x14c3090` whole and arm after this module; this module reads its own sites raw.
`native_gate_ai_wait_rng` keys on the time the engine loaded, whichever reader read it, so both arm together in either
order.

A selected-Wait manifest (`native_gate_world_wait`, `world_wait_rng`, `world_find_rng`) carries the stock reader's bits
for its saved times. That experiment and this module refuse each other in either order (stage `world_wait_manifest`
here, `world_wait_configure` there).

## 2026-10-30: a plain read of the view flag

The original-byte view is asked on every `read_local` of every module, so its "an entry may hold our bytes" flag is
read with a plain volatile load instead of an interlocked operation.

## 2026-12-02: one gate for both X4 builds

The two readers' addresses map to the hotfix build through the build table (`X4P`), like every other site.
