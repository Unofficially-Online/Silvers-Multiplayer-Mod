# Step trace: history

How the Linear step trace followed a Windows against Linux split from a ship's step back to an AI script's position,
in a series of measurements (FR8 to FR25). The module: `diagnostics/traces/step_trace.h` (old `lockstep_step_trace.h`),
its Windows call sites `diagnostics/traces/step_chain_win.h`, its Linux twin `linux/gate_step_trace.h`. Oldest first.

## Where the split started (30 Oct 2026)

Part of the plan to let Windows and Linux clients play together. In a paired Windows and Linux run every object
agreed at tick 1, and at tick 2 574 ships differed in motion by one ulp, positions still equal. The motion watch
showed the watched ones as formation members at attention 2 on the Linear flight model, with no physics body. So the
step that wrote their tick-2 state is the Linear model's: Windows `0xeb27c0`, slot 14 of the vtable `0x2c4f610`
(entry `0x2c4f680`); Linux `0x13ed050` in its vtable entry `0x3b62558`. Both take (model, const vector *, float dt,
double time) and return nothing; the model's Agent is at `+0x10` (Linux `+0x8`), the Agent's ship at `+0xef0` (Linux
`+0xf10`). Model fields sit 0x10 lower on Linux.

The vtable entry is swapped by compare-and-swap to `st_step`, which calls the step it replaced. For a watched ship in
ticks 1..N a record keeps the tick, the call's ordinal for that ship in the tick, the thread, the vector argument, dt
and time, the model's first 0x200 bytes, the Agent's first 0x540 bytes (its three 0x1a0 flight parameter slots) and
both pathing state banks (Windows Agent `+0xad0`, Linux `+0xaf0`) with the read and written bank index (`0x38f4ee4`,
`0x2f4b6f4`), before and after. The one watched ship that still differed at tick 2 differed in rotation rows of its
pose, which the first 0x540 bytes never covered; hence the banks.

## The attitude chain (FR8, FR9; 30 Oct 2026)

The Linear step wrote that ship's tick-2 rotation from equal inputs, with sin(pitch) one ulp apart. The calls of the
step's attitude block are hooked by their rel32 (each hook calls the original and records): the rotation builder
(three angles in, rows `+0x10..+0x3f` of the written bank after), asinf of the current and of the target pitch, and on
Windows the approach helper's three calls (yaw, pitch, roll). Linux has the helper inline, so its builder's stub also
passes the step's dt and Agent, whose rates the row carries. Only inside a watched step (a per-thread mark set by
`st_step`, no TLS) is anything recorded.

The split sat one level up: the target pitch's asinf input, lane 1 of the normalised tangent of the model's path spline
(`Math::CompositeSpline<5>` at model `+0xe0`; Windows `0x30fc40 -> BezierSpline 0x14e4a80`, Linux inline with the same
operations), which the step builds when it sets model `+0x130` (Windows `0xeb1e60`). So the spline is kept after the
step: its header (`+0x10`/`+0x18` segments, `+0x28` starts), the first starts and segments (0xa0 bytes each).

## The formation target (FR17; 31 Oct 2026)

Whole groups of formation wingmen split while their leader stayed equal. `Formation::GetTargetPositionForWingMan`
(Windows `0xe99d70`, Linux `0x1e592d0`; members' Agents at formation `+0x48`, the leader first, the shape at `+0x60`) is
hooked at its two calls. Every complete call was equal on both. Entries are built on the caller's stack and published
complete under the ship's slot lock, because the calls run on worker threads and may overlap the ship's own step;
torn entries had been seen before that.

## The path point conversion and SetTarget (FR18, FR19, FR20; 31 Oct 2026)

The wingman's model target was replaced once by a far, yaw-only point at the same tick on both platforms but not to
the same value: UpdatePathing's non-formation SetTarget, whose matrix is the Agent's first path point (a reference
object's runtime ID at point `+0x10`, a sub ID after it, an offset matrix at `+0x20`) converted into the frame the model
flies in. The conversion calls were hooked (Windows `0xe8be60` at `0xe8cf11`; the inner step from the reference's frame
into the frame object's, Windows `0xe8a4a0`, Linux `0x141f7e0`).

That run never reached the expected Windows call, so SetTarget itself was hooked: the Linear model's vtable slot
(Windows `0x2c4f628 -> 0xeaf620`, Linux `0x3b62500 -> 0x141d140`), which copies the matrix to model `+0x20`. The
tick-2 split was at UpdatePathing's last SetTarget (Windows caller `0xe8d777`), with the stored point equal on both and
the matrix passed 1 to 16 ulps apart. Every float operation of the conversion read so far had the same order on both
(the composition up the parent chain, Windows `0xe8a110 / 0x3dde10 / 0x7461c0`, and the transposed inverse), no
division, so its inputs were measured: each object of the reference's and the frame's parent chain (`+0x70`) is put
through the platform's own hierarchy function from itself to its parent on an identity matrix, which yields its local
transform exactly as the engine composes it. The wingmen's stored path point already differed when SetTarget converted
it, so the path builder `0xe86bb0` was hooked too.

## The highway (FR21, FR22; 31 Oct 2026)

The conversion's reference was a highway. The conversion first calls the reference's point map (Windows vtable
`+0x1520`, Linux `+0x1568`; an empty stub for zones and sectors); the Highway's (Windows `0x5f6480`, Linux `0x15cf8d0`)
reads (x, y, t) on its spline (Highway `+0x608`, an `AffineSpline<3>` over a `CompositeSpline<3>` of Bezier segments),
with the banking `0x5f7520`. Its slot was swapped, and the first call inside a watched ship's open path entry kept with
all the memory the evaluation reads, for an offline emulation of both. The finding (FR22, in the flight parameter
redirect): Windows takes u = i * (1/n) in the highway spline data where Linux divides.

The same day: new path points are appended to the Agent's pending points (`+0x6c0`) by `0xe89e40`, `0xe8afd0` and
`0xe89ed0`, and the path is cleared by `0xe89f10`; each call for a watched Agent keeps an entry. `0xe89ed0`'s vector is
the current points' (Agent `+0x6a8`).

## Who creates the pending point (FR24, FR25; 1 Nov 2026)

New points already differed when UpdatePathing adopted them. Pending points arrive as
`U::Path::AddTargetPointToPathOrder` (Windows vtable `0x2c513d8`, its Execute `0xe98000 -> 0xe89e40`), created by the
queue `0xeadf30` (fourteen callers: the AI move actions' FlightPoint builders) and by the formation propagation
`0xe99950` (each wingman's point = the leader's pending point composed with the shape's offset). Each creation for a
watched ship keeps an entry.

The points were created different by the AI move action itself, from positions the scripts made: `order.fight.patrol`
(create_position in the zone, a random y, get_safe_pos in the zone) and `move.seekenemies` (create_position into the
sector, get_safe_pos with a space reservation). The random parts are the same on both. The GetSafePos solver (Windows
`0x14e4320`, Linux `0x1a4b9f0`) pushes the point through the zone's boxes with different code (Linux has per-axis flags
and other push-out helpers). So the chain is measured for watched ships (the script context's AI context, its entity,
its ancestors up to eight): the create_position and get_safe_pos results, the transforms inside CreatePosition, and
each solver call inside a watched get_safe_pos whole, with every box passed.

## A late window (4 Nov 2026)

For a cross-platform split late in a run (a ship's attitude parted after a gate jump between ticks 1860 and 1890),
`step_trace_arm(N)` above 600 traces the 60 ticks ending at N, which one ship's records keep within the 512 records.
The warp watch (`determinism/random/warp_rng.h`) follows the same watched ships.

## Where it stands

The measurements fed the flight parameter redirect (`native_gate_fp_redirect`, an excluded mixed-platform option).
Native Linux work stopped on 4 Dec 2026; no tool reads STEP_TRACE_ROW lines.

## Record layouts (the source comments before the reshape)

The word layouts of a step record's parts, as the module's comments had them (9.00 RVAs; Linux where it differs).
Words are 4 bytes. A record prints as STEP_TRACE_ROW lines of at most 0x100 bytes each; keys are
`world_identity_key` of a runtime ID (any class), 0 when none; "thread" is 0 on the UI thread.

### The step record
25 rows: the arguments, the model before (2 rows) and after (2), the Agent before (6) and after (6), the pose before
(4) and after (4). The arguments row holds the vector argument (16 bytes), dt and time. The model's first 0x200 bytes;
the Agent's first 0x540 bytes (its three 0x1a0 flight parameter slots); the pose is the Agent's two pathing state banks
(position, three rotation rows, linear and angular velocity: 0x60 bytes of each 0x1a0; Windows Agent `+0xad0`, Linux
`+0xaf0`) with the read and written bank index (Windows `0x38f4ee4` / `0x2f4b6f4`). A full ring drops records
(counted). The model's fields sit 0x10 lower on Linux (`+0x88`, the last step time, is `+0x78` there).

### part=chain (FR8)
ST_CHAIN_WORDS words: [0] ST_CHAIN_TAG; [1] builder calls, [2..4] its yaw, pitch, roll, [5..16] rows `+0x10..+0x3f`
after it, [17] dt and [18..20] the rates (Linux; 0 on Windows); then five slots of 7 words from [21]: calls, in,
target, rate, dt, period, out (0..2 Windows' approach helper for yaw, pitch, roll; 3 asinf of the current pitch, 4
asinf of the target pitch: in and out only). A slot keeps its first call in the step and counts the rest. Windows' approach
helper takes the angle in, target, rate, dt and wrap period and writes the angle out; Linux has it inline, so there the
builder's stub also passes the step's dt (`[rsp+0x80]`) and its Agent (r12), whose rates `+0x378..+0x380` the row carries.

### part=spline (FR9)
Four rows: n, the spline's 0x30-byte header (`+0x8` k, `+0x10`/`+0x18` segments begin and end, `+0x28` starts), the
first ST_SPLINE_SEGMENTS starts (8 bytes each) and segments (0xa0 each: `+0x18` length, `+0x20`/`+0x30`/`+0x40` the
tangent's three coefficient vectors). The spline is `Math::CompositeSpline<5>` at model `+ST_MODEL_SPLINE` (Windows
`0x30fc40 -> BezierSpline 0x14e4a80`, Linux `0x11672e0` inline with the same operations), built by the step when it sets
model `+0x130` (Windows `0xeb1e60`, Linux `0x1151760`).

### part=formation (FR17)
GetTargetPositionForWingMan (Windows `0xe99d70`, Linux `0x1e592d0`; formation, out mat4, member index, double time; the
members' Agents at formation `+0x48`, [0] the leader, the shape at `+0x60`). Its leader pose is a plain copy of the
leader Agent's read bank (Windows `0xe8a740` flag 0, Linux `0x1427900`), so the hook reads the same bytes. The first
ST_FM_ENTRIES calls since the ship's previous step record, ST_FM_WORDS words each: [0] ST_FM_TAG, [1] tick, [2] which
call (0 the Agent's wrapper, Windows `0xe8b990` / Linux `0x14285e0`; 1 the other), [3] index, [4] members, [5..6]
time, [7] result, [8] thread, [9] read bank, [10..11] the wingman's saved ID, [12..13] the leader's, [14] the shape's
vtable less the image base, [15] the call's ordinal; [16..31] the leader's read bank `+0x00..+0x3f` (position, three
rows), [32..63] the shape's first 0x80 bytes, [64..79] out after, [80..95] out before, [96..111] the wingman's own read
bank `+0x00..+0x3f`, [112..126] the leader's bank `+0x40..+0x7b` (velocities), [127] calls since the previous record
(set when copied). ST_FM_CHUNKS rows.

### part=path (FR18, layout 2 from FR20)
Windows converts the path point in one call (`0xe8be60` at `0xe8cf11`: rdx out, r8 the point, r9 the frame object, two
more objects on the stack; its rcx is dead, so the stub passes the Agent there). Linux has those cases inline in
`0x1431270` and calls the converters itself: the point's local transform `0x14bd2d0` at `0x1431aca`, the conversion into
a frame `0x141fa50` at `0x14326d4` and `0x14326eb` (its stubs pass the Agent, rbx, in rcx). Inside, the step from the
reference object's frame into the frame object's is one call on both (Windows `0xe8a4a0` in `0xe8bd20` at `0xe8bdeb`,
Linux `0x141f7e0` in `0x141fa50` at `0x141fab0`: out, velocity, &ref, &frame, flag); it records only inside an outer
call on the same thread. A point: a reference object's runtime ID at point `+ST_PT_REF`, a sub ID after it, an offset
mat4 at `+0x20`. FR20 adds the other conversions in front of SetTarget (Windows `0xe8bd20` at `0xe8d502` / `0xe8d60f` /
`0xe8d6bc` and the object path `0x3dde10` at `0xe8d5ea`; Linux `0x141fa50` at `0x143235b` and `0x18a2900` at
`0x1432611`).

The first ST_PT_ENTRIES outer calls since the previous step record, complete only, ST_PT_WORDS words each: [0]
ST_PT_TAG, [1] tick, [2] site (Windows 0, then FR20's 1 / 2 / 3 / 4; Linux 0 the local `0x1431aca`, 1 `0x14326d4`, 2
`0x14326eb`, then FR20's 3 / 4; 4 is the object path), [3] result (al; Linux 1), [4] thread, [5] read bank, [6..7] the
ship's saved ID, [8..9] the point's reference object's key, [10..11] the frame object's, [12..15] Windows' two stack
objects', [16] conversions inside, [17] the entry's ordinal since the previous record, [18] its ordinal in the tick,
[19..20] the conversion's reference object's key, [21..22] its frame object's (the object path: its object and frame);
[24..55] the point's first 0x80 bytes, [56..71] out after, [72..87] the conversion's matrix before (the local
transform), [88..103] after, [104..127] the conversion's reference object's controller (`+0x200`) bytes `+0x00..+0x5f`,
[128..151] its frame object's, [152..167] the Agent's read bank `+0x00..+0x3f`, [168..169] / [170..171] the reference /
frame object's parent's (`+0x70`) key, [172..175] the two object pointers between the conversion's begin and end only
(zero when kept), [192..351] the reference chain, [352..511) the frame chain, [511] calls since the previous record (set
when taken). A chain is ST_PT_LEVELS levels of ST_PT_LEVEL_WORDS words: [0..1] the object's key, [2] 1 when it has a
parent and was probed (0: the chain's top), [3] its vtable less the image base, [4..19] its local transform (position,
three rows): the platform's hierarchy function from the object to its parent on an identity matrix (Windows
`0x3dde10(from, inout, to, 0)`, Linux `0x18a2900(rdi, rsi, rdx, ecx 0)`). ST_PT_CHUNKS rows.

### part=settarget (FR19)
The Linear model's SetTarget slot (Windows `0x2c4f628 -> 0xeaf620`, Linux `0x3b62500 -> 0x141d140`; no direct calls on
either; it copies the mat4 to model `+ST_MODEL_TARGET` and stores a3 and a4 != 0 after it). The first ST_SG_ENTRIES
calls since the previous step record, complete only, ST_SG_WORDS words each: [0] ST_SG_TAG, [1] tick, [2] the caller
(return address less the image base; Linux add 0x400000), [3] thread, [4] read bank, [5] ordinal in the tick, [6..7]
the ship's saved ID, [8..9] a3, [10..11] a3's key (as an object), [12..13] a4, [14] the entry's ordinal since the
previous record; [16..31] the mat4 passed, [32..47] the model's target before, [48..51] the 16 bytes after it before
(a3, flags), [52..83] the Agent's first path point's 0x80 bytes (Windows `[agent+0x6a8]`, Linux `[agent+0x6d0]`, a
pointer each), [84..99] the Agent's read bank `+0x00..+0x3f`, [100..115] the model's target after, [127] calls since the
previous record. ST_SG_CHUNKS rows.

### part=pathset (FR20, Windows only)
The path builder `0xe86bb0` (rcx Agent, rdx the path description, r8 a string, r9 an out pointer), the only builder of
an Agent's FlightPoints from a description (through `0xf22ee0` / `0xf29970`), called by the PathingManager at
`0xeac498`. The first ST_PS_ENTRIES calls since the previous step record, ST_PS_WORDS words each: [0] ST_PS_TAG, [1]
tick, [2] thread, [3] the result's low word, [4..5] the ship's saved ID, [6] the entry's ordinal since the previous
record, [7] frames captured, [8..39] the call stack (unwind_capture from the hook: return addresses less the image
base, 0xfffffffe outside the image, 0xffffffff none), [40..167] the description's first 0x200 bytes, [168..199] the
Agent's first path point before, [200..231] after (0xff when none), [232] 1 when the point's address changed, [233] the
ordinal in the tick, [255] calls since the previous record. ST_PS_CHUNKS rows (zero on Linux).

### Path-set entries of the point calls (FR21, FR22; tag ST_PC_TAG, Windows only)
New points are appended to the Agent's pending points (`+0x6c0`) by `0xe89e40` (rcx Agent; from `0xe95f7e`),
`0xe8afd0` (from `0xe9acd0`) and `0xe89ed0` (rcx the vector; from `0xe8ef47`), and the path is cleared by `0xe89f10`
(rcx Agent, dl flag; seven calls). The pathset layout, with: [3] the site, [8..39] the call stack, [40..45] the pending
and current points' vector headers, [52..87] the first pending point, [88..123] the point the call adds (0x90 bytes;
pc_add2's 0x40), [124..159] the current points' last one after the call, [168..199] / [200..231] the first current
point before / after, [234..239] their vector header after it. `0xe89ed0`'s vector is the current points' (Agent
`+0x6a8`).

### part=hwcap (FR21)
The Highway's point map (Windows `0x5f6480`, Linux `0x15cf8d0`, at vtable `+0x1520` / `+0x1568`) reads (x, y, t) on its
spline `[hw+ST_HW_SPLINE]`, a `Math::AffineSpline<3>` over a `Math::CompositeSpline<3>` of Bezier segments, with the
banking `0x5f7520` / `0x15cf540` (hw, t). Inside a watched ship's open path entry the first call since the previous
record is kept, complete only, with the memory the evaluation reads; the banking's call sites record their result into
the open capture. ST_HW_WORDS words: [0] ST_HW_TAG, [1] tick, [2] thread, [3] read bank, [4..5] the ship's saved ID,
[6..7] the image base, [8..9] the highway, [10..11] its key, [12] banking calls inside, [13] the first one's t, [14] its
result, [15] memory blocks, [16..31] the matrix before, [32..47] after, [48..127] the highway's bytes
`+ST_HW_BASE..+0x140`, [128..] blocks of {address (2 words), bytes, 0} and the bytes (padded to 16): the AffineSpline
(0x40), its knots, the CompositeSpline (0x40), its knot pairs, its segments (0xa0 each, as many as fit),
[ST_HW_WORDS-1] calls since the previous record. ST_HW_CHUNKS rows.

### Path-set entries of the creations (FR24; tag ST_OC_TAG)
Pending points arrive as `U::Path::AddTargetPointToPathOrder` (Windows vtable `0x2c513d8`, its Execute
`0xe98000 -> 0xe89e40`; Linux `0x3b650d0`, `0x13cc8d0`), created by the queue (Windows `0xeadf30`: manager, ship
runtime ID, point, issuer; fourteen callers, the AI move actions' FlightPoint builders `0x6e0450..0x6e0e30`,
`0x5686d0`, `0x64ec20`, `0xea1870`, `0xea1960`; Linux `0x13e1040`, four callers) and by the formation propagation
(Windows `0xe99950`, from UpdatePathing `0xe8eee2`; Linux inlined at `0x1447823` in `0x1444c70`, with the same operation
order): each wingman's point is the leader's pending point P composed with the shape's offset O,
((O.x P.r0 + O.y P.r1) + O.z P.r2) + P.pos. Words: [3] the site (Windows 0 the queue's point copy at `0xeadf86`, 1 the
propagation's at `0xe99ce9`; Linux 0 `0x1429c79`, 1 `0x1447823`, 2 `0x1c8d0c6`, 3 `0x1cf0b86`), [7..39] the call stack
(Windows; Linux [7] 1 and [8] the site), [40..41] the point's reference key, [42..43] the issuer's key (the queue's
fourth argument; 0 at Windows' propagation), [44] the layout (0 Windows: reference `+0x10`; 1 Linux: `+0x8`), [48..63]
the point's mat4 (`+0x20`), [64..99] its 0x90 bytes, [100..115] O (the propagation; 0xff otherwise), [116..131] P's
mat4, [132..133] P's reference key.

### Path-set entries and part=spcap of the AI position chain (FR25; tags ST_SP_TAG, ST_SP_CAP_TAG)
The CreatePosition evaluation (Windows `0xc6f7b0` / Linux `0xd04a50`: the value, the coordinates, the object's
transform GetTransformRelativeTo `0x3db8a0` / `0x18a0090` at `0xc6fb48` / `0xd04c09`, the random point on the sphere
with the portable acosf, sinf and sincos in the same order), the GetSafePos evaluation (`0xc72380` / `0xd05ae0`) into
Zone::GetSafePos (`0x835b80` / `0x1155360`) or the sector's (`0x786d10` / `0x1d36d90`), whose solver (Windows
`0x14e4320` / Linux `0x1a4b9f0`) pushes the point through the zone's boxes. The watched ship is found through the
script context Value's AI context, its entity and its ancestors (`+0x70`) up to ST_SP_DEPTH, the first with a watched
key; UI thread only, where the scripts run.

Path-set entries (ST_PS_WORDS words): [3] the site (0 the create_position result as the action stores it: Windows
`0xbe0c86` / Linux `0xde1116`; 1 the get_safe_pos result: `0xbe23aa` / `0xde56b7`; 2 a transform inside the
CreatePosition evaluation), [7] the depth of the match, [8..9] the entity's key, [10] the chain's sequence number, [11]
the layout (0 Windows, 1 Linux); results: [16] the Value's tag, [18..19] its payload, [20..23] the position (payload
`+0x20`, tag 0x63; 0xff otherwise); transforms: [16..17] the object's key, [18..19] the ancestor's, [20..21] the time
(double), [22] the flag, [24..39] the matrix before, [40..55] after, [56..95] the object's first two levels as the path
part probes them (key, probed, vtable, its local transform).

The solver's calls inside a watched get_safe_pos (a gate that the evaluator's calls into the zone's and the sector's
GetSafePos leave: the context and the stack pointer, valid while that call is open on the UI thread) are kept whole:
ST_SP_CAPS a record, ST_SP_WORDS words, part=spcap: [0] ST_SP_CAP_TAG, [1] tick, [2] thread, [3] the gate (0 zone, 1
sector), [4..5] the ship's key, [6] the slot index, [7] the boxes, [8] kept, [9] layout, [10] the sequence number,
[11] the solver's caller (return address less the image base), [12..15] the point before, [16..19] after, [20..23] the
direction (Windows the fourth argument, Linux rdx), [24..27] the move direction (Windows the eighth, Linux r9; 0xff
when null), [28] the radius, [29] Windows' fifth / Linux xmm1, [30] Windows' seventh (allow y) / Linux r8d, [31] Linux
ecx (0xffffffff on Windows), [32] Windows' ninth / Linux xmm2, [33] Windows' sixth, [64..] the boxes as passed (0x70
bytes each, at most ST_SP_BOXES), [ST_SP_WORDS-1] solver captures since the previous record. Each hook calls the
original once with the same arguments.
