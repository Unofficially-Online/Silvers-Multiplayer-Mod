# Dock controller state: history

The module: `determinism/flight/dock.h` (before the move `lockstep_dock.h`). Newest last.

## 2026-10-27: why the dock controllers are read apart
A ship that docks or undocks is not flown by its navigation controller: X4 gives it a DockMovementController or an
UndockMovementController, which has no navigation agent buffers to read or to initialize. Its transform comes from a
native evaluator that takes three poses, the initial linear and angular velocity, a start time, an animation
selector and two boolean options (undocking: two poses, start time, selector, one option). Those inputs are the whole
state, so the census reads them as exact bits and a difference between PCs shows as a different text.

The text leaves out vector padding (the fourth lane) and the owner pointer, which differ per process. An option byte
other than 0 or 1, or any value that is not finite, makes the read fail instead of producing a text.

The three evaluator functions are pinned before the first read, because the layout read here is only valid for the
code it was taken from.
