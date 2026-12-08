# Render RNG split: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/render/render_rng.h`. Newest last.

## Origin

The frame diet's rng_split site (reports/REWRITE-FRAME-DIET.md), reimplemented for the gate. It started as a
determinism experiment (off by default) and is on in every session today.

## X4's render step and the thread RNG (9.00)

VBI slot 10 is X4::GameRender::Move 0x121c1f0: Render (vfunc 2) of the four render banks (VbiTable +0x110..+0x128:
UI, character animation, GameClient), then the release tail at `*(0x6adfc30)`. The GameClient bank 0x122bfc0 renders
every universe camera (U::Camera slot 3, 0x983160, then Scene::Render). That costs about 150 thread-RNG steps per
frame on the MoveWorker's word TLS+0x318: the scene render helper 0x77b890 per rendered zone, SpawnEffect 0xd73e00
and the effect creator 0xd717a0. The count is a function of what the camera sees, so it differs per client.

The MoveWorker's frame (MoveWorker::Run 0xef4400): Gravidar PublishResults; wait for FrameTick; the pathing kick
(path_release, ReleaseSemaphore at 0xef4614; with native_gate_seed_rng the per-frame seed of TLS+0x318 is written
here); SyncThreadGameTime; the camera pre-pass 0x97a160 (list resets, no RNG); then VBI slots 0..16 in index order
(0xef4681). Slot 3 GameClient::Move runs events, MD and AI scripts; slot 6 UI Lua; slot 10 this render; slot 11
U::JobEngine 0xf0b870, whose job-ship spawns (ShipGenerator::Generate 0xc841b0 -> Random::U64 0x14dde20) draw from
the same word right after the render. With the per-frame seed the camera's draws reach slot 11 of the same frame;
without it, every later draw.

## The split

The X4::GameRender vtable entry 0x2c8ac10 (vtable 0x2c8ac08, slot 1, Move) points at a wrapper: a data write only, no
code thunk. The wrapper runs slot 10 with TLS+0x318 holding a private render word, seeded at arming and continued
across frames, and puts the caller's word back afterwards, also when an exception unwinds (`__try/__finally`). Only
the MoveWorker (TLS+0x314 == 1, as accept_ui) is split; the loading bank on the main thread passes through. Observe
mode keeps the wrapper but not the swap, and measures slot 10's draws on the simulation word instead.

The step count is measured by walking X4's generator (the Random::*State family 0x14ddb30..0x14ddcf0, model in
tools/dev/rng_steps.c) from the word before to the word after, up to 65,536 steps.

## Not covered: universe IDs

The render walk creates welding effects of construction mass traffic (WeldingMassTrafficBehavior 0x89a7d0 ->
SpawnEffect -> CreateEffectObjectCreator 0xd73060 -> AssignNewID 0xcc220) from the one FIFO free list of the
AutoIDMap (`*0x6cf1500`: head +0x50, tail +0x54, insert counter +0x38). The `ids=` field counts insertions while slot
10 runs, on any thread. They are kept out by other means (the runtime ID modules).

## The framediet DLL

The framediet DLL patches this entry and the camera context entries (the GameClient bank 0x2c8abe0, U::Camera slot 3
0x2bae1b8). Its skips would change what slot 10 draws and allocates, so either one refuses when it finds the other.

## The hub of the display-only modules

Every display-only module enters and leaves around X4's render inside this wrapper, in a fixed order (last in, first
out): the step samples (render_display, render_smooth, render_shots, render_foot), then pilot_predict's presentation,
render_display's offsets, the camera follow, the other cameras, the shots, the people on foot, the radar, the own
guns' aim, the map watch, the display clock, the effect clock, the long-range scan's charge ring. `render_rng_in_slot`
tells other modules that the frame thread is rendering, not simulating.
