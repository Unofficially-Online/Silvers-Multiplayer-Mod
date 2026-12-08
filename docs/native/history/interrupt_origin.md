# Interrupt origin: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/interrupt_origin.h`. Newest last.

## 2026-10-27: shared, pinned caller provenance

Several diagnostics wanted to know which X4 code started an AI interrupt run (the run-range entry of an ExecState). A
return address alone is not enough: an address inside the image could be any call. So only nine direct calls are
known origins: three in AIDirector::Move, two in the AI call-stack context setup, one each in three other AI functions
and in IncludeInterruptActionsAction::Execute. Each one's five call bytes (`e8` and a relative displacement) are
checked, and the functions holding them are pinned whole. The provenance is local to this X4 build.

AIDirector::Move and the run-range entry are patched by the gate itself (the AI word and the interrupt jump). To pin
them, the module copies them, writes our patches' original words back into the copy and hashes that: only an exact
patch this gate owns may be undone for hashing.

Results: a verified known site (source 1), an unknown call inside the image (2), an address outside the image or
before the check (3, never taken for one of our own adapters), a known site whose bytes or ownership no longer verify
(4). Consumers turn it on separately, after the AI and interrupt hooks are installed; one failed later check takes
the authority away from all of them.

## 2026-12-02: both X4 builds

The call sites and pins map to the hotfix build through the build table.
