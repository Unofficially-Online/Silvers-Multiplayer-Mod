/* Solver scope: which flight call a motion-solver call belongs to, for the solver observer.
 * A scope is a small record on the caller's stack, chained per thread; it reads and writes nothing of X4.
 * Kinds: 0 a flight callback the observer leaves out, 1 the player's controller, 2 a fixture ship's agent.
 * Declared before flight.h, because the flight wrapper opens scopes; solver.h implements them.
 * Inert unless native_gate_player_solver_observer is on (diagnostic, off by default).
 * History: docs/native/history/solver.md */

/* Entry points (defined in diagnostics/traces/solver.h).
 *   solver_scope_begin(scope, kind, self, agent, slot, actor)
 *                             determinism/flight/flight.h (kinds 2 and 0) and players/player_observer.h
 *                             (kind 1): before the X4 call they wrap, in X4's per-frame flight update
 *   solver_scope_end(scope)   the same callers, after the wrapped call */

/* ---- Scope type ---- */

/* An observation bracket owned by the opening thread's stack; never an X4 context. */
typedef struct solver_scope {
    struct solver_scope *previous;
    void *self, *agent, *slot;
    uint64_t tick;
    DWORD thread;
    unsigned kind, actor, active;
} solver_scope;
static void solver_scope_begin(solver_scope *, unsigned, void *, void *, void *, unsigned);
static void solver_scope_end(solver_scope *);
