# Request scope: history

Why the scope type is declared on its own. The observer itself: `docs/native/history/request.md`.

## A forward declaration for the Agent hooks (27 Oct 2026)

Added with the request observer, which records the velocity requests a ship's flight model sends while X4 updates its
Agent. The Agent hooks (`determinism/navigation/agent.h`) are included long before the observer (`request.h`),
because the observer needs the flight, solver and path modules above it. So the scope record and the two scope calls
are declared in this small file, which comes before both. The file only holds observation scopes. It is neither pilot
authority nor one of X4's own controller contexts.

## Nested Agents shadow the parent

An Agent that is not one of the registered ships can run inside a registered ship's update. It opens its own scope
with actor 0 and no record, so a request made inside it can never be filed under the outer ship's saved ID. The
request test checks this case, a second scope for a ship that already has one open, an unbalanced close, and a full
scope table.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
