# Interrupt step: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/interrupt_step.h`. Newest last.

## 2026-10-27: read-only instruction trace

Inside an observed interrupt run of a fixture actor's script (the owned fixture interrupt bracket), each instruction
X4 runs is recorded: its position, the next position, the node's type and action (as image offsets), its chance, the
ExecState flags before and after, and the thread's RNG word before and after. The original instruction evaluates its
own chance, conditions and action; nothing is replaced. It was added with the interrupt trace and the nested action
and NPC trigger observers, to find which instruction of a script drew differently on two clients.

## 2026-10-27: shared thunks

The jump from X4's step function goes through a thunk pair that holds the relocated first bytes. The shared thunks
are sealed before the main hook is published.

## 2026-10-28: exception unwind

A native exception passing through the step closes the sample and counts a fault, so the "active" pointer never
dangles.

## 2026-10-30: never fatal

Failures to read are faults (`interrupt_faults.h`), a full table counts as dropped; neither ends a session.

## 2026-12-02: both X4 builds

The entry maps to the hotfix build through the build table.
