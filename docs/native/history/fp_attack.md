# FP attack capture: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/fp_attack.h`
(before the move `lockstep_fp_attack.h`). Its Windows part: `fp_attack_win.h`; Linux: `linux/gate_fp_attack.h`.
Newest last.

## 2026-11-01: the attack computation, call by call

Why: a Windows client and a Linux client split a Xenon corvette's shield at tick 546 by one binary32 ulp (Windows
0x439128e1, Linux 0x439128e2). The step comes from out-of-sight combat (aiscripts fight.attack.object.fighter):
get_attackstrength (GetAttackStrength, Windows 0x4f43d0 / Linux 0x1d1b9d0) with its weapon loop (0x4f2c10 /
0x1deb960) gives binary64 damage values; apply_attackstrength rounds $result_hullshield to float and applies it
(0x5209c0 / 0x17f8d90, then ApplyDamage). Every operation of that chain read statically was equal; what differed
had to be an input at the call (the distance at the current time, the thread's random word, a weapon's damage) or an
operation not read yet. This capture shows which, call by call, on both executables. It found the drone path's four
factors (drone_factors.h).

How: the calls of the chain go through hooks. Each hooked call site's rel32 leads to a stub on the fp redirect page
(Windows: its page; Linux: the thunk) whose jmp [rip] reaches a C hook with the callee's own arguments; the stub keeps
the caller's stack, so stack arguments and the return address are where the callee expects them. The hook calls the
original callee once with the same arguments and returns its result. Only these call sites change, so no other
caller of these functions sees a hook (the damage add is a leaf some callers keep registers across: Windows 0x81fc87
reads r8 after it). A Linux rel32 must lie in one 16-byte line. The sites:
- gas: the script action's calls of GetAttackStrength (Windows 0xbcda62, 0xbcdac7; Linux 0xe07346, 0xe077cb);
- wl: GetAttackStrength's call of the weapon loop (0x4f55f8 / 0x1d1c48b);
- dps: per-weapon damage (0xf1140 / 0xf05ff0) from the weapon loop and the drone path;
- add: the damage struct's += (0xf0260 / 0xf05be0) in GetAttackStrength, the weapon loop, drones, missiles;
- rng: Random::FloatState (0x14ddc90 / 0x1a491c0) in the weapon loop and the drones (and Linux's inlined module
  path);
- dist: the object distance at a time (0x3e1160 / 0x1dea820) in GetAttackStrength;
- apply: ApplyAttackStrengthAction's damage call (0x5209c0 / 0x17f8d90).

What is kept: a gas call is captured when its tick lies in [first, last] and its attacker or target is watched
(every call without a watch list); the other kinds only inside a captured gas call on the same thread (seq = order
of entry within it); apply by the same window and watch rule on its own (call = 0). Per call, all as bits: the tick,
the thread, the thread's game time and random word before and after (for rng the draw's own state), the attacker,
target and object keys (saved IDs; `r<runtime>` otherwise), the arguments that can differ, and the damage
structures (+0x8..+0x47: hull, shield, shield-only and hull-only doubles, the maximum, the three factors, the flags)
before and after. Nothing is written to the game and nothing native is called but the original, once. The rows are
FP_ATTACK_ROW lines; tools/dev/census_fp_attack.py aligns two clients' calls and prints the first differing input or
operation.

The arguments are normalized so that both platforms print the same positions (a value only one platform passes is
0 on the other):
- gas: list4 != 0, list5 != 0, b7, b8, b9, i10, and Windows' float 11;
- wl: a6, a7 (double), a8 (float: distance - radius), a10, a11, a12, a14 (float), a15 (float), a17, a18,
  list4 != 0, list5 != 0, Windows' a16 (double), Windows' a19; obj = a13;
- dps: the flag byte; obj = the weapon;
- add: none; label = the accumulator (gas.out1/2, wl.out1/2, local);
- rng: bound (float), result (float);
- dist: time (double), the third argument, the mode, the result (float); obj, obj2 = the two objects;
- apply: the flag byte; ret = the result byte.

The platform part provides the calling thread's words (`fa_tls_rng`, `fa_tls_time`, NULL when none), the site table
and hooks, and the install; this file holds the state, the capture, rows, status and the arm checks.

## 2026-11-01: an exception through a captured call

An exception that unwinds through a captured get_attackstrength closes its context (the Windows hook's `__finally`):
no row, the thread's next call is captured again, and the count of open calls stays right (`unwound=`).
