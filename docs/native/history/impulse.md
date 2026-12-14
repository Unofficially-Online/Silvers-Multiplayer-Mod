# Impulse: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/impulse.h`. Newest last.

## 9 Nov: impulses at the battle's tick 28

At the battle's tick 28 between the Windows and the Linux gate, a fixture ship's body 0 got two impulses at a point
before the Jolt step, each followed by the record copy-back into the navigation controller (Windows `0xbf27d`, Linux
`0xee81f3`). The first left Windows and Linux bit-identical; the second did not (one actor's angular y, another's
linear z). Linux's rows reproduced its own result from their inputs; these rows show whether Windows gets another
impulse or point, or applies the same ones differently.

Site: Jolt's Body::AddImpulse(impulse, point), inlined into BodyInterface::AddImpulse at `0x1405910` (rcx Body*, rdx
&impulse, r8 &point; Linux `0x1a7fc90`), pinned over 32 bytes. Its first five bytes become a `jmp rel32` to a stub on
a page near the image (safe_pos_order's scheme, as nav_refresh_watch), with the other threads frozen and none inside
those bytes. The trampoline runs the two relocated instructions (`mov rax, rsp; sub rsp, 0xd8`) and jumps to `+10`;
its unwind entry (the allocation) is registered and never revoked. The pin view keeps X4's bytes for other modules.
A call on the UI thread inside the window, on a body whose record (Body `+0x50`) is one of a fixture ship's two
records (`+0x260` body 0, `+0x268` body 1), records the impulse, the point, the body's pose, its MotionProperties'
first 0x60 bytes and its velocities after; every other call just runs the original. Checked every gate tick (stop
207), restored by compare-exchange at the stop; a foreign value is never overwritten.

Arming again with the same window answers 1 and changes nothing (the probe's arming block runs again on a
loading-UI reload); another window is refused.

## 27 Nov

The stub page's frames are walked by the gate's stack tests (x4/unwind.h).
