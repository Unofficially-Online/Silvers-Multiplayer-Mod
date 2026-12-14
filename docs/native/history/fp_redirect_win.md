# FP redirect on Windows: history

What was found, and why the code is the way it is. Module:
`src/native/engine/determinism/float/fp_redirect_win.h` (before the move `lockstep_fp_redirect_win.h`). The shared
part: `fp_redirect.h`; the Linux twin: `linux/gate_fp_redirect.h`. Newest last.

## 2026-10-30: the refresh's hooks, all inside the refresh

The refresh 0xea1e80 (rcx owner, rdx slot = r15 throughout, r8b flag; 0xb9f bytes). Its callers are not patched:
other modules pin their code (the world hash's nav layout 0xea4e90 holds two of them, 0xea50ec and 0xea50fc; the
creation trace and registry origin pins 0xea8cf0; the virtual players 0xd8ddb0), and the first run stopped there.
Everything patched lies inside the refresh, whose bytes only this module and the parameter option (4096, at boot)
pin.

The getter path begins at G4 0x5f91b0, called at 0xea22b3: its stub passes r15 (the slot) as a fourth argument. G0
0x5f9340 is called at 0xea22ca (rcx comp = r14, rdx [owner+0x28], r8 rbp+0x50), M 0xea3dc0 at 0xea28fd (+0x4) and
0xea2932 (+0x0) (xmm0 a, xmm1 b, xmm2 c, r9b flag). Every path to the single ret passes 0xea29bc (mov r13d,0x300;
reached from 0xea1f45, 0xea2993, 0xea29a6, 0xea29b4 and by falling through; nothing enters its bytes 1..5), after
the last write to +0x0/+0x4/+0x24 and with every volatile register dead: a jmp there leads to a stub that calls
`fr_tail_hook(r15)` with rsp 16-aligned (the body's frame), does the mov and jumps back to 0xea29c2.

The frame: rbp = entry rsp - 0x128, the query vector at rbp-0x10 (w at rbp-0x8), the getters' buffer at rbp+0x50,
so w = buffer - 0x58. comp[A] = +0x5f4 (+0x24 = 1/that, at 0xea23da), comp[B] = +0x5f8. Pins: the refresh's bytes
(its patched ones as the file has them) and M's.

## 2026-10-30: the first call and the writer

The first call 0x6dc610 is called at 0xea1f2a on every path (rcx [owner+0x28], rdx slot, r8b flag, xmm3 time, two
more on the stack). Inside it, v comes from 0x3dc040 at 0x6dcce6 (rcx ship, rdx v = rsp+0x40, xmm2 time, r9, three
on the stack; d is xmm7, callee-saved, which the stub passes as an eighth argument), and the writer 0x6db200 is
called at 0x6dcbda (the 'mulps' branch, four arguments) and at 0x6dcaaf (the watched ships' path: rcx o20 = rdi, rdx
r13, r8 rsp+0x70, r9 slot). K = [[0x6cf1538]+0x300] (r15, loaded at 0x6dcbb0).

The writer's layout on Windows: the table [0x6cf1538] (+0x5050 scale, +0x300 K, +0x318 clamp), D +0x904..+0x914,
the multipliers +0x988..+0x994 (applied by 0x6db600), the ship's virtuals +0x1fe8..+0x2008. Pins: the first call's
block from its table load to the end of the +0x0..+0x1c block (0x6dcbb0), the defaults struct's last movups to the
writer's call (0x6dca83, its rel32 as the file has it), and the writer with its multiplier helper to that one's ret.

## 2026-10-31: the spline length sites

The two composite-spline builders that inline BezierSpline::Set: 0x857960 (CompositeSpline<5>: the path spline
build 0xeb1e60 calls it at 0xeb2774; also 0x81190d and 0xebca7c) and 0x31c640 (the same template, 8 callers). Both
end every segment with the same tail: mulss V,xmm13 (0.5); ucomiss V,xmm14 (0.0); movss [r10+rax+0x18],V; jne +9;
mov dword [r10+rax+0x18],1.0. V = xmm4 at 0x857f71, xmm9 at 0x31cc01. The segment record is r10+rax; its control
points are stored at +0x60..+0x90 before (0x857e5c..0x857e92, 0x31caf2..0x31cb22; rax loaded at 0x857e45 / 0x31cad5,
neither register written since). A jmp over the mulss (5 bytes, the whole instruction) leads to a stub: the mulss;
rax, rcx, rdx, r8-r11, xmm0-5 and V saved (rsp 16-aligned below the old one, rbp kept); `fr_len_seen(which, r10+rax,
V[0])` stores the length; V[0] = its result, lanes 1-3 as they were; everything back; jmp to the tail's end
(0x857f8c / 0x31cc1c), where the flags are dead (inc rbx, then add rdx writes them all). The tails' other bytes stay.
No branch of either function and no rel32 call or jmp of .text lands inside a tail. No exact-reciprocal window
overlaps a tail (the last ends at 0x857f67 / 0x31cbf8). Pins: each block from its rax load to the tail's end,
through the view (its exact-reciprocal windows as the file has them).

The same day the length sites were armed after the exact-reciprocal rewrite. A site's tail is checked against other
patches with its own raw-against-viewed compare, not with the gate's overlap test: the exact-reciprocal view answers
"yes" for the whole image once it is armed, which it is before this module in the boot (an earlier arm refused
there).

## 2026-10-31: the Bezier handle sites

The same builders' handle length where the caller left it 0: s = d * xmm8 with xmm8 = 0.333333343f (Linux divides by
3.0): mulss xmm2,xmm8 (f3 41 0f 59 d0, the whole instruction) right after an exact-reciprocal window that makes
d = sqrt(...) (the windows {0x857d11,8}, {0x857de8,8}, {0x31c9a1,8}, {0x31ca78,8} end at the sites; their
trampolines return there). 0x857d19 / 0x31c9a9 is the out-handle (then a jmp to its store [r9+rbx*8+4]), 0x857df0 /
0x31ca80 the in-handle (its store [rcx+rbx*8+8] next). A jmp over the mulss leads to a stub (the length stub's frame,
no leading instruction): `fr_handle_seen(which, xmm2[0], xmm8[0])`; xmm2[0] = its result. The flags are dead there
(comiss 0x857dbe / 0x31ca4e and ucomiss 0x857f76 / 0x31cc06 come first); no branch of either builder and no .text
rel32 lands in bytes 1..4; xmm8 is written only by the prologue's load (0x857c7b / 0x31c90b) and the epilogue. Pins:
each builder from that load to its in-handle's end, through the view.

## 2026-10-31: the PointGuard angle site

PointGuardFormationShape vtable slot 6 (0xe9c380) forms the slot's angle as: 0xe9c4bc movss xmm0,[0x2cbeab4] (pi_f,
f3 0f 10 05 f0 25 e2 01); 0xe9c4c4 divss xmm0,xmm2 (xmm2 = (float)(m+1)); 0xe9c4c8 mulss xmm1,xmm0 (xmm1 =
(float)rem); 0xe9c4cc movaps xmm0,xmm1; call 0x1750210 (sincos). A jmp on the movss leads to a stub (the length
stub's frame, V = xmm1): `fr_pg_seen(0, xmm1[0], xmm2[0])`; xmm1[0] = its result; back to 0xe9c4cc, whose movaps
hands it on (xmm0, dead until there, is not restored by native either). Both conversion paths (signed, and the
halving one for values of 2^63 and more) join at the movss; the only branch to it is 0xe9c4a5 (to its first byte);
no branch of the function and no .text rel32 lands in 0xe9c4bd..0xe9c4cb; the flags are dead (the call at 0xe9c4cf
comes first); no volatile register is read after the call before being written. Pins: the whole function through
the view, and pi_f. No other module patches or pins this function.

## 2026-10-31: the highways' spline data

Highway::SetSpline 0x5f8e80 builds the highways' spline data in the load, after this module is armed: its spline
property's init 0x972400 calls the copied composite's ComputeLength(100) (0x97267a; CompositeSpline 0x30f0d0: each
segment's ComputeLength through its vtable, the sum, the knots 0x31c430), then the AffineSpline over it (0x5f2e10,
constructor 0x65a580) and the speeds (+0x5f4/+0x5f8 = affine total / (affine[+0x18] * a global factor), 0x5f53b5).
- BezierSpline::ComputeLength 0x14e4f20 (rcx the segment, edx n; length at +8; u = i*(1/n), 1.0 at 0x2cbe5d4) is
  reached only through the BezierSpline vtable 0x2a84ef8's +0x28 (0x2a84f20; also the abstract base's 0x2a84fc8,
  never an object's): the composites' 0x30f0d0 and the path builder's ComputeLength(10) at 0x896642. That slot is
  swapped: `fr_bl_hook` runs native, then `fr_bl_seen` on a BezierSpline (vptr 0x2a84ef8, whose +0x10, 0x14e4a20, is
  the chord D(a,b) the strict code repeats). Pins: 0x14e4f20 and 0x14e4a20 to their rets, the +0x10 slot, 1.0.
- The AffineSpline constructor's knot weight: 0x65a66e divss xmm2,xmm1 (xmm2 = 2.0 from xmm6, 0x2cbe918; xmm1 =
  sqrt(s_i-1) + sqrt(s_i)); 0x65a672 mulss xmm2,xmm0 (xmm0 = p_i - p_i-1). A jmp on the divss leads to a stub (V =
  xmm2): `fr_aff_seen(0, xmm1[0], xmm0[0])`; xmm2[0] = its result, lanes 1-3 as they were (zero, from the movss
  load); back to 0x65a676 (movaps xmm0,xmm2; addss ...), xmm0/xmm1 as native left them. The flags are dead (the cmp
  at 0x65a697 comes first); no branch and no .text rel32 lands in 0x65a66f..0x65a675; no exact-reciprocal window and
  no other module's patch or pin there. Pins: the constructor 0x65a580..0x65a740 through the view, and 2.0.

## 2026-10-31: the velocity site

The Linear step 0xeb27c0 (rdi the model, rsi the written pathing bank) stores the bank's velocity on the branch with
[model+0x95] set as (s,s,s,0)*row2, s = xmm11 (the speed, maxss'ed with xmm12 = 0.0, xorps at 0xeb2873 and never
written again in the step): 0xeb32fb je 0xeb331a ([rdi+0x95] clear: the other branch, a plain (0,0,s,0) store,
untouched); 0xeb32fd movaps xmm2,xmm11; movaps xmm3,xmm11; unpcklps xmm2,xmm12; unpcklps xmm3,xmm11; movlhps
xmm3,xmm2; 0xeb3310 mulps xmm3,[rsi+0x30]; 0xeb3314 movups [rsi+0x40],xmm3; 0xeb3318 jmp 0xeb331e (movups
[rsi+0x50],xmm4). A jmp on the first movaps leads to a stub: that block as it stands (27 bytes, position
independent), then the length stub's frame (V = xmm3): `fr_vel_seen(0, rsi, xmm11[0])`, which stores ours in
'redirect' and returns native's lane 0, so every register leaves as native left it; back to 0xeb331e. The flags are
dead (the comiss at 0xeb3322 comes first); no branch and no .text rel32 lands in 0xeb32fe..0xeb3301 (the step's only
branch into the block's range is 0xeb32fb to 0xeb331a, the other branch, which stays native). Pins: the whole step
through the view (the world trace's pin, 0xeb27c0 + 5212 bytes) and the block's bytes from the site to the back.

## 2026-11-01: the facing site

m (the largest heading angle) is xmm1, stored at [rdi+0x98] by 0xeb3a6c; 0xeb3a7c comiss m,pi/2; 0xeb3a83 jbe
0xeb3a91 (above: +0x9c = 0, untouched); then 0xeb3a91 mulss xmm1,[0x2cbe484] (k = 0.636619747f); 0xeb3a99 movaps
xmm0,xmm13 (1.0, loaded at 0xeb286a, callee-saved and not written again before the epilogue); 0xeb3a9d subss
xmm0,xmm1; 0xeb3aa1 movss [rdi+0x9c],xmm0. A jmp on the mulss leads to a stub: that block with its operand on the
stub page (a copy of k, which the pins hold equal to the image's), then the length stub's frame (V = xmm0):
`fr_fac_seen(0, [rdi+0x98], xmm0[0])`; xmm0[0] = its result, lanes 1-3 and xmm1 (m*k) as native left them; back to
0xeb3aa1, whose store and the comiss at 0xeb3aa9 (the blend toward 0.5) then take it. The flags are dead there. The
step's only branch into 0xeb3a91..0xeb3aa0 is 0xeb3a83 (to its first byte); no .text rel32 lands inside. Pins: the
whole step through the view, the block's bytes from the site to the back, and k.

## 2026-11-01: the size radius

The script properties size and coresize: the component property evaluator 0xcedeb0 (jump table 0xd0bdf0 by
property id - 3) reaches them as: case 'size' (0x4b1, 0xd08b64) takes the component's bounding box (vtable +0x14b0;
a ship's is its definition's, [component+0x60]+0x140) and jumps from 0xd08ba1 to 0xd0042b; case 'coresize'
(0xd003e0) falls through to it with a sector's core box; then 0xd0042b mov rcx,rax; 0xd0042e call 0xb3520 (movss
xmm0,[rcx+0x20]; ret: the box's radius); 0xd00433 mulss xmm0,[0x2cbe918] (2.0); movaps xmm1,xmm0; mov rcx,r15; call
0xd0ffc0 (the float result: rcx and xmm1 only); jmp 0xd0bdbf.

The radius is cached when a box is set: radius = |half| = rcp(rsqrt(hx*hx + (hy*hy + hz*hz))) with the half size at
+0..+8 (0xb34d0 and the other writers; Linux's writers 0xa3e9e0, 0xb99fa0, 0x1172520, ... in the same order). The
exact-reciprocal table rewrites those writers (the leaf ones came later), but a ship's box belongs to its definition,
built when its macro first loads: in a test lane that is the new game from the start menu, before the gate arms
anything, so the cached radius keeps Windows' approximate bits while Linux's preload is exact from process start
(Measured: a ship's get_safe_pos radius, this.ship.size + 200m, was 6540.0 against 6540.85; 3170.0 = rcpss(rsqrtss(x))
on that CPU for every x whose sqrt is Linux's 3170.4248). The call's rel32 is redirected to a stub on the page (jmp
[rip] to `fr_size_hook(box)`): native = box+0x20 as the getter reads it; ours = sqrt(hx*hx + (hy*hy + hz*hz)). The
getter clobbers only xmm0 and the hook the volatile registers, of which the evaluator reads xmm0 (and r15) after the
call; no branch, rel32 or jump-table entry lands in 0xd0042f..0xd00432 (safesize jumps from 0xd08bc6 to 0xd00433,
after the call). 'redirect' takes ours only within 2^-9 of native: rcp(rsqrt) is within 3*2^-12 of |half|, so a
radius set some other way is left alone. Pins: the block 0xd0042b..0xd0044b through the view, the getter's six bytes
and 2.0. No other module patches or pins the block.

The size fields are appended by `fr_status_win`, so the shared header stays as the Linux gate compiles it (its .so
unchanged); the gate binds the Lua status to `fr_status_win`.

## 2026-11-01: the solver's entry

The GetSafePos solver 0x14e4320 (rcx the boxes vector, rdx the point, xmm2 the radius, r9 the direction, then a5, a
word the solver never reads, the allow-y byte, the move direction and a9; its callers 0x7870ae, 0x7875c6 and 0x837179
read only the point after it). Its entry, mov rax,rsp; mov [rax+0x18],rbx (7 bytes, no rip operand), becomes jmp
rel32 to the entry stub; the trampoline replays both and jumps to 0x14e4327 (the step chain's scheme; with the
step chain armed, its entry hook owns those bytes and routes the call here). Pins: the solver's 0x567 bytes through
the view (the step chain's), the entry's 5 original bytes raw.

The same day the attack capture's stubs and the drone factor stubs joined the page.

## 2026-11-27: stack walks through the stub page

Every stub that calls from the page has an unwind entry: the tail (jumped to from 0xea29bc: sub rsp,0x20 after its
mov), the v stub (called: sub rsp,0x58), the length-stub frames (jumped to from their sites, the leading instruction
first: push rbp; mov rbp,rsp, then rsp aligned and lowered, so rbp is the frame), and the drone factor stubs (jumped
to: lea rsp,[rsp-0x80]; push i; their op is called by the drone common entry, a leaf).

## 2026-12-02: one gate for both X4 builds

The original bytes whose RIP-relative operands move between builds (the PointGuard movss, the facing block, the size
call) come through the build map (`X4EXPECT`; the macro names the array inside itself); the facing block is mapped
per build too.
