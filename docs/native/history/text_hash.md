# Text hash: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/text_hash.h`. Newest last.

## 2026-10-30: split out for the Linux gate
The FNV-1a 64 of a script's name keys the saved-Wait streams. It moved to its own file so that the Linux gate's
AI wait port (`linux/gate_ai_wait.h`) and the Windows saved-Wait modules compute the same key from the same code.
