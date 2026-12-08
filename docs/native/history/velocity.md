# Velocity trace: history

The module: `diagnostics/traces/velocity.h` (before the move `lockstep_velocity.h`). Newest last.

## 2026-10-27: observing the velocity feedback
Added with the first fixture battles, to see whether the physics and controller feedback into a ship's navigation
differed between PCs. `NavigationController::SetVelocity` (vtable slot 8) converts a velocity to zone-relative and
queues a velocity order; the wrapper records the wanted velocity and the controller's 32 bytes of velocity state
in the pathing-state bank that is read this frame (`g_PathingStateBufferIndex`, banks of 0x1a0 bytes), before and
after the call. The slot in the virtual table is swapped, not the code, so restore is one compare-and-swap.

The module refuses to install next to the old fixed-tick DLL, which hooks the same paths.

## 2026-12-02: both X4 builds
Addresses map through the build table to the hotfix build.
