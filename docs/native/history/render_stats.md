# Render statistics: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/census/render_stats.h`
(gate.render_stats). It is read only and client local; the differential render test is `tools/dev/render_parity.py`.

## The counter block (1 Dec 2026)

X4 9.00 keeps a block of 32-bit event counters that it only increments, one `inc dword [rip+x]` site per counter.
The block is zeroed once at X4's start (`0xfa7f90`: `mov r8d,0x290` / `lea rcx,[0x6adfc6c]` / memset). The
simulation never reads them, so a copy changes nothing. The module reads 75 words from `0x6adfc68` (word i at
`0x6adfc68 + 4i`). The counters, by the function that increments them:

| Words | Incremented by |
|---|---|
| 0x6adfc68 | 0x1009b30 |
| 0x6adfc6c | the render queue's LOD pick 0x74ff70 (every entry: an object asked for its LOD, by the client's own camera; docs/LAUNCHER.md "Detail settings") |
| 0x6adfc70 | U::Positional::vfunc693 0x751770, the draw entry of every positional object |
| 0x6adfc74..c80 | 0x751a10 (four branches) |
| 0x6adfc84..cbc | the render queue's node functions 0x74db30..0x74fdba (0x74dd4f, 0x74e452, 0x74ec2f, 0x74f484) |
| 0x6adfcc0, cc4 | U::BodyClass::QueueRenderObjects 0x382a70 (render objects of bodies queued) |
| 0x6adfcc8..cec | 0xf9d100, 0xf6b8c0, 0x74af30, 0xf8df30, 0xf8e0f0, 0xfb3840 |
| 0x6adfcf0 | 0x74ff70 (a later branch of the LOD pick) |
| 0x6adfcf4..d18 | 0xfb3840, 0xfb4240 |
| 0x6adfd28, d2c | EffectObject creations tried and culled by the camera distance (0xd717a0; determinism/attention/region_camera.h reads them too) |
| 0x6adfd30..d50 | the scene's per-rendered-zone helper 0x77b890 (presentation/render/render_rng.h) and Scene::vfunc915 |
| 0x6adfd54..d60 | the field render pass 0xeeb650 (each node of an active field against the view; region_camera.h 'fields') |
| 0x6adfd80, d84 | SpawnEffect 0xd73e00 and EffectObject creation 0xd717a0 |
| 0x6adfd88..d90 | 0xfffba0, U::UniverseMapBehavior::vfunc11 0xdb8580 |

The same counters on two clients of one session differ by what each client's own camera draws. That difference is
what the render test compares: one client's view of a spot against another client's view of the same spot.

The pins are the zeroing at `0xfa81e8` (13 bytes, its target the block) and two increments (`0x74ffe9` in the LOD
pick, `0xd7241f` in EffectObject creation) whose targets must be the block's words. Another build fails the pins and
nothing is read.

## Cleared every frame (2 Dec 2026)

The first live run of the render test found nearly every in-game reading at 0 (the region camera's effect counts
from the same words too). X4 clears the block every frame by a path not found here: there is no other rip-relative
store or memset to it than the start's. Read from outside the process at random moments, the words held a frame in
progress (for example LOD picks 192, draws 342). So the test now samples them from outside each client
(`tools/dev/render_stats_sampler.py`, the same addresses). The in-game answer stays as the moment's values, and the
test adds what is not 0.
