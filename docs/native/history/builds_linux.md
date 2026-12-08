# Builds (Linux): history

What was found, and why the code is the way it is. The module: `src/native/engine/x4/builds_linux.h` (was
`lockstep_builds_linux.h`). Newest last.

## Why it exists
The shared headers name X4 addresses through x4/builds.h's macros, which map a 9.00 RVA to the running build. The
Linux gate pins one build and keeps its own site list (linux/gate_sites.h), so there every macro takes the RVA as it
is and the shared headers compile unchanged.
