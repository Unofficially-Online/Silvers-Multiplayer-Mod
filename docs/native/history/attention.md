# Attention timer: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/attention.h`
(before the move `lockstep_attention.h`). Newest last.

## 2026-10-27: the battle fixture's attention refresh aligned

X4's own distance-based choice of attention levels is kept; only the battle fixture's randomized refresh schedule is
aligned, because a change of attention rebuilds an object's physical child shapes. A hook at the entry of X4's object
attention timer (`0x6d1ff0`, a jump to the gate's thunk) runs every fixture actor's call with the thread's random word
seeded from (tick, actor, call number) and puts the word back afterwards. With the initial refresh option, an actor's
first admitted call sets its next due to "now minus one step", so it re-evaluates at once. Boot options choose both
(stop reason 53 when the hook cannot be installed, 54 when a call fails).

## 2026-10-28: the random word restored through an exception

The word is put back in a `__finally`, so a native exception that unwinds through the call cannot leave the seeded
word behind (prefix-only unwind data for the relocated prologue, registered the day before).

## 2026-10-29: every portable object (native_gate_attention_all)

The object attention timer `0x6d1ff0` is called from U::Object::Move `0x6ccf90` and from the container Move tail
`0x7f5e14`. Once the thread's game time (TLS `+0x300`) reaches the object's `+0x2e0`, it sets
`+0x2e0 = now + 0.75 s + Random::FloatState(TLS + 0x318, 0.5 s)` and calls SetAttention(object, 1).

Loading leaves `+0x2e0` at a value from that client's own loading frames. So the first admitted re-evaluation of a
non-fixture object lands on a tick that differs per client, and since every later due starts from that tick, the
schedule never lines up again. Seen with identical cameras: one level-9 evaluation alternating between the clients at
ticks 48/63, 100/135, 154/197, and so on, every 45-75 ticks.

The fix: at the first admitted call per portable key (the saved ID, or the created ID with portable created keys),
`+0x2e0 = now - dt`, so the object re-evaluates at once; and every admitted call runs with the thread's random word
seeded from (tick, key) and restored afterwards, so the next due no longer depends on the frame's earlier draws either.
Fixture actors keep their own path; objects without a portable key keep the native path and are counted (distinct ones
by runtime ID, this client only: the count compares across clients). Only the frame thread and admitted frames. The key
table is insert-only; a full table is a failure (stop reason 54).

## 2026-10-30: the Linux gate shares 'all'; dt is the session's step

`linux/gate_attention.h` includes this file with `ATTENTION_OWN_PLATFORM` defined: it takes the 'all' part only
(arming, first call, the seeded call, status); the fixture path, the hook and its install are each platform's own. The
due's offset is `ATTENTION_DUE` (Windows `+0x2e0`, Linux `+0x2d8`).

"Now minus one step" became the session's step length (native_gate_tick_hz: 60, 40, 30, 20) instead of 1/60.

## 2026-12-02: one gate for both X4 builds

The timer's pin and entry are mapped to the hotfix build through the build table like every other pin.

## 2026-12-03: the step's game time under SETA

The "one step ago" stand-in takes the step's game time (`gate_step_dt`, dt times the SETA speed; the same bits at
speed 1).
