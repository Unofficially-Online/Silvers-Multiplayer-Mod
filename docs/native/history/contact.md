# Contact: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/contact.h` with its part
`contact_properties.h`. Newest last.

## 27 Oct

A read-only trace of XPhys::XContactListener::RecordContact (`0xb75a0`, 1846 bytes) for collisions with a registered
fixture ship: no contact, body, shape or solver setting is changed. Its entry gets a `jmp` into thunk slot 848 by
one 64-bit compare-and-swap; restore swaps back. The physics DLL and the fixed-tick DLL patch the same code: with
either loaded the trace refuses to install.

The manifold is Jolt 5.5's single-precision ContactManifold: two inline arrays of 64 Vec3, their live counts at
`+0x30` / `+0x440` and their points at `+0x40` / `+0x450`. Unused capacity and vector storage lanes are left out when
the rows are formatted.

The same day the body property update (`0x51bd40`) got its own trace (contact_properties): it can remove and
re-append active Jolt bodies. It shares contact's checked body reader and failure counter, and is installed with it.

## 30 Oct and 8 Nov: more scenes

A body's scene is named by comparing its record's scene with X4's scene globals (A `0x38f0748`, B `0x38f0740`, the
third `0x38f0738`) and with the gate's own scenes C, D, E.. (determinism/attention/view_scenes.h, up to `VIEW_MAX - 2` of them).
The array of those scenes is declared here because the body reader needs it before view_scenes is included.

## 27 Nov

The thunk's stub page got a frame of its own, so the gate's stack tests walk past it (x4/unwind.h).
