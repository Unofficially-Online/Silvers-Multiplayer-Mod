# Thunk page: history

What was found, and why the code is the way it is. The module: `src/native/engine/x4/thunk_page.h` (was
`lockstep_thunk_page.h`). Newest last.

## One page, execute-read for good
Every hook whose entry is rewritten needs the displaced prologue bytes to run somewhere. All of them live in one
shared page. Once published it is execute-read and never changes protection again: another hook's stub may be
running on any thread at that moment, and a write-protect flip would fault it. Installers therefore only compare
bytes; they never rewrite the page after publication.
