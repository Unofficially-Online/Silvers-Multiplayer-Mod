/* Join watch: the hot join's diagnostic watch. Rows of chosen objects around a join (JOIN_WATCH) and hardware
 * write and execution breakpoints on their fields (JOIN_REFWATCH), on the saver and the joiner.
 * Use it to find which state a joiner's load leaves apart from the session, object by object.
 * Turn on: native_gate_join_watch (up to 8 portable IDs), _watch_span; native_gate_join_refwatch, _at, _from,
 *   _peek. Diagnostic, off in every session; read only, apart from the breakpoints and X4's const predicates.
 * Kept in C as a tool (RESHAPE cut proposal, area C): not ported; the join's Rust port calls it at the same
 *   points or leaves it out. Moved out of session/join/join_world.h by cut group 6a.
 * History: docs/native/history/join_world.md */

/* Entry points (callers in session/join/ unless named).
 *   join_watch_arm(tick)             the saver's capture and the joiner's admission: the watch's steps
 *   join_watch_session(t, tick)      the saver's capture: the watched objects' runtime IDs and the rows of T
 *   join_watch_runtime(s, mine, id)  the joiner's admission: a watched portable ID's runtime ID
 *   join_watch_dump(side, tick)      the admission (side j) and the probe: the rows of every watched object
 *   join_watch_probe(completed)      every step: the watch after T+1, T+2 and up to the span; REFWATCH
 *   join_watch_add(portable)         session/join/join_lua.h, gate.join_watch
 *   join_rw_add, join_rw_peek_add    session/join/join_lua.h: refwatch fields
 *   join_rw_load_prepare(t)          the joiner's load: refwatch targets
 *   join_rw_load_hit(object, id)     session/join/join_ids.h, during the load */

/* Parts, in include order; folder session/join/join_watch/.
 *   state.h      the watched objects and the rows' limits
 *   helpers.h    add, arm, X4's const calls, keys, hex rows; the watched portable IDs' runtime IDs
 *   refwatch.h   REFWATCH: the fields, the vectored handler and the debug registers of every thread
 *   dump.h       the rows of each watched object level by level, and the hooks' rows since the last dump
 *   probe.h      the saver's side, the span, the early refwatch and the step probe */

#include "session/join/join_watch/state.h"
#include "session/join/join_watch/helpers.h"
#include "session/join/join_watch/refwatch.h"
#include "session/join/join_watch/dump.h"
#include "session/join/join_watch/probe.h"
