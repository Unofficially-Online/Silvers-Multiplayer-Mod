/* Request scope: the open Agent update that a ship's velocity requests belong to.
 * The Agent hooks come before the request observer, so the scope type and its two calls are declared here.
 * Every Agent update opens a scope, and the observer files each request under the innermost open one.
 * Turn on: native_gate_player_request_observer (diagnostic, off). Off, a scope opens and closes empty.
 * Limits: an unregistered Agent inside a ship's update opens its own empty scope, never the ship's.
 * History: docs/native/history/request_scope.md */

/* Entry points (defined in diagnostics/traces/request.h; called by determinism/navigation/agent.h).
 *   request_agent_begin(scope, actor, agent)   start of every Agent update; actor 0 when unregistered
 *   request_agent_end(scope)                   end of the same update: close it, take the after-snapshot */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_player_request_observer   diagnostic, off: keep a record of each scope and its requests
 *   native_gate_path_lean                 on: with the observer off, a scope opens without the lock */

/* ---- Scope type ---- */

/* One open Agent update on the caller's stack, chained per thread. It observes only: no pilot authority. */
typedef struct request_agent_scope {
    struct request_agent_scope *previous;
    void *agent;
    uint64_t tick;
    DWORD thread;
    unsigned actor, record, active, requests;
} request_agent_scope;
static void request_agent_begin(request_agent_scope *, unsigned, void *);
static void request_agent_end(request_agent_scope *);
