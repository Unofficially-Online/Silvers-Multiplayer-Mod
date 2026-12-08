# Step chain (Windows): history

The module: `src/native/engine/diagnostics/traces/step_chain_win.h` (was `lockstep_step_chain_win.h`). It is the
Windows part of the step trace's chain rows (FR8 and later).

## FR8 (30 Oct 2026): the Linear step's pitch chain
The Linear flight step's attitude block reads the current pitch (asinf of the clamped bank row), the target pitch
(asinf of the target's y), runs an approach helper for yaw, pitch (no wrap) and roll, and builds the rotation. After
each of these calls the step uses only callee-saved registers and memory, so a C hook with the same signature that
calls the original and records can stand in for it. Each call's rel32 lies inside one 16-byte line and is swapped to
a stub on a page within rel32 reach. While armed, hash_ok and read_local see the original bytes, so other modules'
pins over the step (the world trace's) keep passing. Portable math may have moved asinf's entry; these calls reach it
as any other caller does.

## FR17: the formation target
GetTargetPositionForWingMan, called by the agent's wrapper and one other caller, is recorded with its member index
and time.

## FR18 and FR20: the path point's conversions
UpdatePathing converts the agent's first path point before it hands it to SetTarget. The converter stores rcx to its
home slot and reuses that slot as a local, never reading rcx, so the stub puts the agent there; the stack arguments
stay where a jump leaves them. FR20 adds the other conversions in front of SetTarget.

## FR21 and FR22: highway banking and pending points
The highway's point map calls its banking; the wingmen's points pass through four helpers (append to the pending
points, add, push to a vector, clear at seven sites). Each hook passes four registers and two stack words on. FR22:
the vector handed over at one site is the CURRENT points' vector, not the pending one's, so FR21's way of finding the
agent from it never matched (10,869 calls, none kept); the agent is now taken per site.

## FR24: where pending points are created
The order queue copies the point into the new order (its fourteen callers all pass there), and the formation
propagation builds each wingman's order inline and finishes the point with a template.

## FR25: the AI position chain
create_position and get_safe_pos results are stored through one setter; inside the evaluations the object's transform
and Zone/Sector GetSafePos reach the safe-position solver. The three calls leave a gate record (the context Value and
the stack pointer) that is believed only on the UI thread, on its stack, while the call's return address still sits
there. The solver gets an entry jump whose trampoline holds its first two instructions (no RIP-relative operand).

## Site details (the source comments before the reshape)

The register conventions and addresses of every swapped call, as the module's comments had them (9.00 RVAs). In a
later step they become one patch-site fact each.

### FR8
FR8 on the Windows X4 9.00 executable (diagnostics/traces/step_trace.h, native_gate_step_chain; diagnostic,
read-only, default off). Included by core/gate.c only. Linux twin: linux/gate_step_trace.h. The Linear step
0xeb27c0's attitude block, 0xeb379b..0xeb3917: the current pitch asinf(clamp(bank row2.y)) at 0xeb37ff, the target
pitch asinf(clamp(T.y)) at 0xeb3892 (asinf 0x1b43ce0, xmm0 in and out; portable math may have moved its entry, which
these calls reach as any other caller does), the approach helper 0xeb1db0 (rcx &angle, xmm1 target, xmm2 rate, xmm3
dt, fifth argument the wrap period; nothing returned) for yaw 0xeb386f, pitch 0xeb38b5 (period xmm12 = 0.0: no wrap)
and roll 0xeb38f2, and the rotation builder 0x34bff0 at 0xeb3912 (rcx the written bank, xmm1 yaw, xmm2 pitch, xmm3
roll; rows at +0x10..+0x3f). After each of these calls the step uses only callee-saved registers and memory, so a C
hook with the same signature that calls the original and records stands in for it. Each call's rel32 lies inside one
16-byte line; it is swapped to a stub (jmp [rip]) on a page within rel32 reach. Pins: the block and the helper, as
the file has them; while armed, hash_ok and read_local see the original rel32 bytes (fp_patch_view), so other
modules' pins over the step (the world trace's) keep passing.

### FR17
FR17: GetTargetPositionForWingMan (rcx formation: members' agents at +0x48/+0x50, shape +0x60; rdx out mat4; r8 the
member index; xmm3 the double time; returns al), called by the agent's wrapper 0xe8b990 (formation agent+0xf20,
index +0xf28) at 0xe8ba17 and by 0xe9a909 at 0xe9a977; pinned with the wrapper.

### FR18
FR18 (diagnostics/traces/step_trace.h): UpdatePathing 0xe8c380 converts the agent's first path point at 0xe8cf11:
0xe8be60(rcx -, rdx out mat4, r8 the point [agent+0x6a8], r9 the frame object, [rsp+0x20] / [rsp+0x28] two more
objects; returns al), then hands out to SetTarget (0xe8cf52, [model+0x18]). 0xe8be60 stores rcx to its home slot and
reuses that slot as a dword local, never reading rcx, so the stub puts the agent (r15 of 0xe8c380, set once from its
rcx) there; the stack arguments stay where a jump leaves them. Inside, 0xe8bd20(out, point, frame) calls the
conversion 0xe8a4a0(rcx out, rdx velocity 0, r8 &ref, r9 &frame, [rsp+0x20] byte 1) at 0xe8bdeb. Pinned: 0xe8be60,
0xe8bd20 and the caller's bytes 0xe8cef6..0xe8cf55 (the stack arguments, the point load, the call, the SetTarget
call).

### FR20
FR20 (diagnostics/traces/step_trace.h): UpdatePathing's other conversions of the path point, the ones in front of
SetTarget at 0xe8d774 (FR19's caller 0xe8d777): 0xe8bd20(rcx out, rdx [r15+0x6a8], r8 the frame rbx; returns out) at
0xe8d502, 0xe8d60f and 0xe8d6bc, and the object path 0x3dde10(rcx the reference object rsi, rdx the matrix, r8 the
frame, r9 0 (xor r9d,r9d just before)) at 0xe8d5ea. Their stubs pass the agent r15 in r9 (free at the first three,
always 0 at the fourth, which the hook passes on). 0x3dde10 is also the hierarchy function the level probes call
(ST_HIER). The path builder 0xe86bb0(rcx agent, rdx description, r8 string, r9 out) at 0xeac498 (the
PathingManager's 0xeac380). Pinned: the window 0xe8d4e1..0xe8d6e0 (the four calls and their argument setup),
0x3dde10 and 0xe86bb0 (their .pdata extents) and 0xeac470..0xeac49d.

### FR21
FR21 (diagnostics/traces/step_trace.h): the Highway's point map 0x5f6480 (pinned with its ret, ST_HW_SHA) calls the
banking 0x5f7520(rcx the highway, xmm1 t; xmm0 out) at 0x5f6643. The wingmen's points: 0xe89e40(rcx agent, rdx the
point) at 0xe95f7e (appends to the pending points +0x6c0), 0xe8afd0(rcx, rdx agent, r8 the point) at 0xe9acd0,
0xe89ed0(rcx the vector, rdx the point) at 0xe8ef47 and 0xe89f10(rcx agent, dl) at seven sites; each hook passes
four registers and two stack words on (the targets take at most three). FR22: the vector 0xe8ef47 hands over is the
CURRENT points' (0xe8dfc0: rdi = lea [rsi+0x6a8], rsi the agent, [rbp-0x50]), not the pending ones', so FR21's
rcx-0x6c0 never found the agent (pc_vec 10869 calls, pc_kept 0): the agent is now taken per site (stc_pc_agent).
Pinned: 0x5f6480..0x5f6a12 and the four targets' entries.

### FR24
FR24 (diagnostics/traces/step_trace.h ST_OC_TAG): the pending points' creations. The queue 0xeadf30(rcx manager, rdx
the ship's runtime id -> rdi, r8 the point -> r14, r9 the issuer -> rbp) copies the point into the new order with
0xeaa6f0(rcx order+0x10, rdx r14) at 0xeadf86 (rdi and rbp hold the ship and the issuer there; its fourteen callers
all pass here); the formation propagation 0xe99950 builds each wingman's order inline and finishes the point with
0xeaa980(rcx order+0x10, rdx its template) at 0xe99ce9 (r12 the wingman's ship runtime id, loaded at 0xe99c57; the
offset O at [rsp+0x30..0x6f], stored at 0xe99ab7..0xe99acd; the leader's pending point at [rsp+0x208], its rdx kept
at entry). Both targets take rcx and rdx only and return rcx. Stubs: 26 mov r8,rdi; mov r9,rbp; 27 mov r8,r12; lea
r9,[rsp+8] (the caller's rsp). Pinned: 0xeadf30, 0xeaa6f0, 0xe99950, 0xeaa980 to their ends.

### FR25
FR25 (diagnostics/traces/step_trace.h ST_SP_TAG): the AI position chain. The create_position result is stored by
CreatePositionAction::Execute 0xbe0ba0 through 0xcc6710(rcx the variable, rdx the context Value, r8 its name, r9 the
Value) at 0xbe0c86, the get_safe_pos result by GetSafePosAction::Execute 0xbe2320 likewise at 0xbe23aa (each a hook
that reads the Value and calls the original). Inside the CreatePosition evaluation 0xc6f7b0 (r12 the context Value
from its r8, once), the object's transform 0x3db8a0(rcx object, rdx matrix, xmm2 time, r9 ancestor, [rsp+0x20] flag)
at 0xc6fb48; the GetSafePos evaluation 0xc72380 (r12 the context Value, reloaded at 0xc72b15) calls Zone::GetSafePos
0x835b80 at 0xc72e84 and the sector's 0x786d10 at 0xc72f89, both of which reach the solver 0x14e4320(rcx the boxes
vector, rdx the point, xmm2 radius, r9 the direction, then a float, a word, the allow-y byte, the move direction and
a float). Stubs: 30 (the transform) and 31/32 (the GetSafePos calls) leave a gate (mov r11,&gate; mov [r11],r12; mov
[r11+8],rsp) and jump to the hook (30) or the original (31, 32); the solver gets an entry jump (its first five bytes
in one line) to a stub, the hook calls the original through a trampoline with its first two instructions (mov
rax,rsp; mov [rax+0x18],rbx; no rip operand) and a jump to 0x14e4327. The gates are believed only on the UI thread,
on its stack, while the return address of their call (0xc6fb4d; 0xc72e89, 0xc72f8e) still sits there. Pinned:
0xbe0ba0, 0xbe2320, 0xc6f7b0, 0x3db8a0, 0xc72380, 0x14e4320 to their ends.
