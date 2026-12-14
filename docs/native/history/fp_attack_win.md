# FP attack capture on Windows: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/fp_attack_win.h`
(before the move `lockstep_fp_attack_win.h`). The shared capture: `fp_attack.h`. Newest last.

## 2026-11-01: the call sites and their arguments

The stubs live on the fp redirect page (one `jmp [rip]` to the hook per kind, 0x20 apart), so the capture arms only
after the fp redirect. The arguments as the call sites pass them (rcx, rdx, r8, r9, then the stack; the first four
are integers or pointers at every hooked call, so a hook taking `uint64_t` stack slots passes every byte unchanged):
- GetAttackStrength 0x4f43d0 (attacker, out1, out2, list4, list5, target, b7, b8, b9, i10, b11: the action stores a
  byte in the eleventh slot), from the action 0xbcd8a0 at 0xbcda62 and 0xbcdac7;
- the weapon loop 0x4f2c10 (attacker, out1, out2, list4, list5, a6 byte, a7 double, a8 float distance, target, a10,
  a11, a12, a13 object, a14 float, a15 float, a16 double, a17, a18, a19), at 0x4f55f8;
- per-weapon damage 0xf1140 (weapon, out, -, flag byte), at 0x4f3739 (the loop) and 0x4f27e0 (drones 0x4f1eb0);
- the damage add 0xf0260 (acc, addend; returns acc; a leaf), at 0x4f3f4d and 0x4f3f62 (the loop), eleven sites in
  GetAttackStrength, 0x4f42fb (missiles 0x4f40a0), 0x4f27a0 and 0x4f2b49 (drones);
- Random::FloatState 0x14ddc90 (state, bound in xmm1; returns a float), at the loop's eight and the drones' nine
  sites;
- the distance 0x3e1160 (a, b, c, time in xmm3, mode, s6; returns a float), at 0x4f4b86, 0x4f4bce, 0x4f4f68. Its
  callers pass five arguments, but it owns a sixth slot and writes it (0x3e1191, 0x3e123b, [rbp+0x77] = entry rsp +
  0x30), so the hook declares six: the native's write lands in the hook's own outgoing area, never in its frame;
- the apply's damage 0x5209c0 (target, attacker, struct, p4, p5, flag; returns the result in al), at 0xbceb0f.

Pins, through the original-byte view: the eleven functions the sites and the hooks' argument layout depend on; each
site's raw bytes are e8 + rel32 to its callee, and the view shows the same.

## 2026-11-01: the leaf hooks keep the registers their callers keep

Live, the first captured call crashed (access violation at tick 66). The leaf add 0xf0260 writes only rax and
xmm0-5, and MSVC's GetAttackStrength relies on that: it loads the accumulator into rcx once and passes it to the next
add again (0x4f5629 -> 0x4f56e1, 0x4f5764 -> 0x4f5820 -> 0x4f58ba -> 0x4f5971), and it tests r8d (the flag at
[rbp-0x80]) at 0x4f572b after two adds. A C hook keeps none of these. On the fast path the tail call happened to
leave rcx = acc (r8 = 0, the scope argument: the virtual at 0x4f5737 was called where native skips it); a captured
call returned with rcx = whatever the record copy left, and the next add read and wrote through it.

So the leaf kinds (the add, and the draw 0x14ddc90, whose hot path keeps rcx, r8-r11 and xmm1-5) enter through
`fa_keep_add` / `fa_keep_rng`: they keep rcx, rdx, r8-r11 and xmm1-5 around the C hook (a superset of what the
natives keep; rax and xmm0 are the results), pass the site's return address for the scope, and carry SEH unwind
information (.pdata), so a stack walk or an exception passes through them. The other kinds' callees write every
volatile register (checked through their calls' transitive write sets), so their callers rely on none.

Checked offline over every hooked call: with each callee's transitive write set and the registers a later call
takes as input, exactly the five add sites above read a register the native keeps; every stack argument slot each
callee touches lies inside what its hook passes.

An exception that unwinds through a captured get_attackstrength runs the hook's `__finally`, which closes the
context (no row; the thread's next call is captured again).

## 2026-12-02: one gate for both X4 builds

The site and pin addresses are 9.00 RVAs mapped to the running build through the build table.
