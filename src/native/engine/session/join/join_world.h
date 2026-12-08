/* Join world: the hot join's world side table, the state X4's save rounds, resets or leaves out.
 * A joiner loads the session's save, and without this state it would part from the session at once.
 * The saver captures it at the join's step T, by portable ID; the joiner writes it into its loaded objects.
 * Turn on: native_gate_join (set by the join tooling); the opt-in sections are join defaults, on in every
 *   play session with joinable slots. Limits: a strict joiner takes package version 13 only.
 * History: docs/native/history/join_world.md */

/* How it works.
 * Each section is one kind of lost state: a capture on the saver, a write on the joiner.
 * Records are sorted by portable ID and hold no pointer and no runtime ID.
 * Every section enters the portable digest, so all savers must write the same bytes.
 * The joiner finds each object through its own identity table and writes only what differs.
 * A record it cannot place: strict mode refuses the join, report mode counts it.
 * Threads: switches are set by the Lua setters at arming; a section's counters by the main thread at the
 * admission (the JOIN status row reads them); its capture state by the thread that captures it. */

/* Entry points: the saver and its sections (callers in session/join/join.h unless named).
 *   join_object(runtime)             everywhere, other modules too: an object by runtime ID (X4's registry)
 *   join_t1_arm(tick)                saver's capture, joiner's admission: arm the T+1 probe
 *   join_t1_probe(completed, now)    every step: stepped, new-leg and re-targeted models at T+1
 *   join_t1x_row(i)                  session/join/join_lua.h, gate.join_t1_row: steering rows
 *   join_gravd_keep_apply()          after steps T+1 and T+2: the session's cached parents back
 *   join_gravp_restore()             after steps T+1 and T+2: the settled published poses back
 *   join_shoot_late_probe(at)        after T+1 and T+2: weapons whose controller came late
 *   join_jobe_hold()                 during the joiner's load imports: X4's job engine kept idle
 *   join_code_hold(begin)            players/slots/pilot_join.h, around the in-window resume
 *   join_pcf_hook(object, view, f)   called by X4 at its PropagateCacheFlags call sites (x4/thunk_emit.h)
 *   join_watch_arm(tick)             at the capture and the admission: the watch's steps (diagnostic)
 *   join_watch_probe(completed)      every step: the join watch and its dumps (diagnostic)
 *   join_watch_add(portable)         session/join/join_lua.h, gate.join_watch (diagnostic)
 *   join_rw_add, join_rw_peek_add    session/join/join_lua.h: refwatch fields (diagnostic)
 *   join_rw_load_prepare(t)          joiner's load: refwatch targets (diagnostic)
 *   join_rw_load_hit(object, id)     session/join/join_ids.h, during the load (diagnostic)
 *   join_evq_dump(side, now)         session/join/join_lua.h and the capture (diagnostic)
 *   join_rule_restore()              core/gate.c at the stop: X4's vtable entries back
 *   join_rprt_restore()              core/gate.c at the stop: X4's vtable entry back
 * Inside the module: join_capture_* run in the saver's walk or worker pool, join_admit_* in the
 * joiner's admission (both in the second half). */

/* Switches (tools/dev/native_gate_defaults.lua; join defaults: tools/dev/native_gate_join_overlays.py).
 *   native_gate_join                 {save, joiner, absent}: the hot join, set by the join tooling
 *   native_gate_join_undk, _ares, _pcsv, _grav_dead, _gravp_settled, _gravn_extra, _viewl,
 *   _keep_stamps, _anis, _anis_state, _anit, _rcnt, _ecos, _trdn, _code, _engr, _omgs, _resv,
 *   _zref, _bnds                     join defaults: on in every play session with joinable slots
 *   native_gate_join_shoot_far       on with joinable slots (tools/build_play_overlay.py)
 *   native_gate_join_npca            off: NPC activations (NPCA)
 *   native_gate_join_agcb_nav        off: navigation ships' Agent command blocks too (AGCB)
 *   native_gate_join_pend            off: pending view flags (tried and dropped)
 *   native_gate_join_attn_states     off: the native attention change for every settled state apart
 *   native_gate_join_viewf_write     diagnostic, off: the joiner writes the session's view flags
 *   native_gate_join_viewf_bits      diagnostic, 0: only these bits of them (tried and dropped)
 *   native_gate_join_view_skip       diagnostic, 0: view writes left out (1, 2, 4, 8)
 *   native_gate_join_evq_dump        diagnostic: one row per pending event
 *   native_gate_join_watch           diagnostic: watched object rows; _watch_span 2 steps
 *   native_gate_join_refwatch        diagnostic: breakpoint rows; _at, _from, _peek
 *   native_gate_join_rprt, _buildp   diagnostic rows with the watch; _jobcnt_at too */

/* Entry points: the capture walk and the joiner (callers in session/join/join.h unless named).
 *   join_capture_world(t, now)       the saver, at the stop of step T: the object walk on the main thread,
 *                                    the other sections on a pool of worker threads beside it
 *   join_admit_hwcf(s)               the joiner's admission, before the runtime ID skip: highway points
 *   join_admit_world()               the joiner's admission, after the skip: every section in a fixed order;
 *                                    0 is a strict refusal
 *   join_shgr_late(completed)        every tick boundary on an admitted joiner: shield groups X4 made late
 *   join_runtime_of(mine, portable)  session/join/join_body.h too: the joiner's runtime ID of a portable ID
 *   join_poke(at, want, n)           session/join/join_specdrop.h too: X4 bytes written where they differ
 *   join_world_row(rows, fmt, ...)   session/join/join_body.h too: one sampled admission row
 *   join_flight_alloc(bytes)         determinism/scripts/engine_event.h too: X4's own allocator
 *   join_attn_post_on                join_boot_events: during ATTN set, swapped PostEvent sites drop events
 *   jcw_text, join_nav_fields_text,  the JOIN status row: cap_world=, nav_fields=, agent_fields=, attn_high=
 *   join_agent_fields_text, join_attn_high_text */

/* Switches of the walk and the joiner (native_gate_defaults.lua lists them as diagnostic; the join
 * defaults in tools/dev/native_gate_join_overlays.py turn most of them on).
 *   native_gate_join_conn, _warp, _lstn, _srcs, _fobj, _pmod, _need, _acct, _kids, _door (DOOR and DKEY),
 *   _dron, _refp, _spwn, _defr, _bclk, _hwcf, _shgr, _attn_set, _attn_leave, _attn_arrive
 *                                    join defaults: on in every play session with joinable slots
 *   native_gate_join_shpw            off: ship words a load leaves at defaults (no gain)
 *   native_gate_join_shpw_words      experiment, 0x3f: which SHPW words are written (bit k = word k)
 *   native_gate_join_capture_threads tuning: the saver's workers (half the processors, at most 8; 0 none)
 *   native_gate_body_clock           on in every session: the notes BCLK carries
 * Always on: BUPD, LDC and the version 3 to 12 sections. Diagnostic without a switch, at every admission:
 * the BULLET pairing, JOIN_EVQT_DIFF and the created-identity rows. */

/* Parts, in include order (each needs only the ones above it); folder session/join/join_world/.
 * The sections of versions 2 to 13 and the join watch:
 *   health.h             the object lookup, the offsets of versions 2 and 3, HEALTH, POSE, SHIELD
 *   navigation.h         NAV, NAVT, KEYS (version 3); PATH's offsets and shape check (version 4)
 *   flight_1.h           FLIGHT, SPLINE, AGENT (versions 5, 6)
 *   flight_2.h           ROUTE, PARAM, DOCK (versions 7, 8)
 *   steering.h           STEER, STEERPT, UNDK and the steering capture (version 9)
 *   agent.h              the T+1 probe; AGTT, AGCB, PBNK, PEND, ARES: the Agent's other state
 *   pathing.h            the PATH and REGION savers (version 4); the FLIGHT capture's scratch
 *   solver.h             SOLVER, PCSV and BULLET (version 10)
 *   radar.h              GRAV, GRAVC, GRAVS and the GRAVP capture (versions 11, 12)
 *   poses.h              the settled pose restore and the cached parent keep after T+1, T+2; GRAVP's shape
 *   radar_units.h        the radar units, GRAVN, GRAVQ (version 12)
 *   events.h             JOBE and the job hold, EVQ, EVQT, ANIT's listeners (versions 12, 13)
 *   radar_views.h        GRAVD, GRAVB, VIEWL (version 13)
 *   watch_hooks.h        the join watch's state, WATCHPCF rows, WATCHRULE, WATCHAIM (diagnostic)
 *   keep_stamps_hook.h   the keep-stamps hold in X4's PropagateCacheFlags calls
 *   watch_rprt.h         RPRT, the watch's helpers, WATCHREFS, REFCOUNTS (diagnostic)
 *   refwatch.h           REFWATCH: hardware write and execution breakpoints (diagnostic)
 *   watch_dumps.h        OBJSAMPLE, NPCSLOT, LSTN, RSTORE, RGNOBJ, RECYF rows (diagnostic)
 *   watch_dump.h         the watch's rows of each watched object (diagnostic)
 *   watch_probe.h        BAYS, BUILDP, SHIPCODE rows and the watch's step probe (diagnostic)
 * The saver's capture (capture/):
 *   capture/views_weapons.h     VIEWK; SHOOT, ATTK, LIVEF, SPEC, NAVC (version 13)
 *   capture/animation.h         IKV, ANIS, ANIL: skeleton joints and part animations
 *   capture/objects_1.h         RCNT, ECOS, TRDN, NPCA, CODE, ENGR, TURT, BAYF: object state a load resets
 *   capture/objects_2.h         SMOV, OMGS: wreck parts' movement, omega-switched controllers
 *   capture/zone_tables.h       RESV, ZREF: zones' space reservations, the zone reference table
 *   capture/listeners_1.h       CONN, WARP, LSTN: NPC connections, pending warps, listener order
 *   capture/listeners_2.h       SRCS: the sources a script listener is registered on
 *   capture/economy.h           FOBJ, PMOD, NEED: spawned objects, processing modules, resource needs
 *   capture/containers_1.h      ACCT, KIDS, DOOR: accounts, the order of children, dock doors
 *   capture/deferred_events.h   BCLK, DEFR: the body clock's notes, events posted deferred at T
 *   capture/containers_2.h      DKEY, DRON, REFP, SPWN, BNDS: keys, drones, prices, spawns, bounds
 *   capture/ship_state.h        SHGR, SHPW and the RCNT admission
 *   capture/views_grav.h        VIEWP and VIEWF captures, VIEWK's shape, the EVQ census, GRAV's capture
 *   capture/flight_models.h     SPLM and the FLIGHT capture
 *   capture/bodies_agents.h     BODY (join_body.h), BUPD, LDC; the PBNK, AGCB, ARES, AGTT admissions
 *   capture/walk.h              the capture's timing and the object walk
 *   capture/pool.h              the capture worker pool and join_capture_world
 * The joiner's admission (admit/):
 *   admit/hwcf.h                the joiner's ID lookup, HWCF, the sampled admission rows
 *   admit/nav.h                 join_poke and NAV (version 3)
 *   admit/attention.h           ATTN: the direct write, set, states, leave and arrive
 *   admit/created.h             KEYS, SHIELD and the joiner's extra created identities
 *   admit/path.h                REGION and PATH
 *   admit/flight.h              FLIGHT and AGENT (version 5)
 *   admit/route.h               ROUTE, PARAM, DOCK (versions 7, 8)
 *   admit/steer.h               STEER, SOLVER, PCSV (versions 9, 10)
 *   admit/grav.h                GRAV, and the later radar, view, weapon and job sections
 *   admit/splm.h                SPLM (version 12) and EVQT
 *   admit/anit.h                ANIT and the JOIN_EVQT_DIFF rows
 *   admit/views.h               VIEWF's keep set, VIEWK, KEEP STAMPS, the BULLET rows
 *   admit/world.h               join_admit_world: every section in a fixed order, strict refusals */

#include "session/join/join_world/health.h"
#include "session/join/join_world/navigation.h"
#include "session/join/join_world/flight_1.h"
#include "session/join/join_world/flight_2.h"
#include "session/join/join_world/steering.h"
#include "session/join/join_world/agent.h"
#include "session/join/join_world/pathing.h"
#include "session/join/join_world/solver.h"
#include "session/join/join_world/radar.h"
#include "session/join/join_world/poses.h"
#include "session/join/join_world/radar_units.h"
#include "session/join/join_world/events.h"
#include "session/join/join_world/radar_views.h"
#include "session/join/join_world/watch_hooks.h"
#include "session/join/join_world/keep_stamps_hook.h"
#include "session/join/join_world/watch_rprt.h"
#include "session/join/join_world/refwatch.h"
#include "session/join/join_world/watch_dumps.h"
#include "session/join/join_world/watch_dump.h"
#include "session/join/join_world/watch_probe.h"
#include "session/join/join_world/capture/views_weapons.h"
#include "session/join/join_world/capture/animation.h"
#include "session/join/join_world/capture/objects_1.h"
#include "session/join/join_world/capture/objects_2.h"
#include "session/join/join_world/capture/zone_tables.h"
#include "session/join/join_world/capture/listeners_1.h"
#include "session/join/join_world/capture/listeners_2.h"
#include "session/join/join_world/capture/economy.h"
#include "session/join/join_world/capture/containers_1.h"
#include "session/join/join_world/capture/deferred_events.h"
#include "session/join/join_world/capture/containers_2.h"
#include "session/join/join_world/capture/ship_state.h"
#include "session/join/join_world/capture/views_grav.h"
#include "session/join/join_world/capture/flight_models.h"
#include "session/join/join_world/capture/bodies_agents.h"
#include "session/join/join_world/capture/walk.h"
#include "session/join/join_world/capture/pool.h"

#include "session/join/join_world/admit/hwcf.h"
#include "session/join/join_world/admit/nav.h"
#include "session/join/join_world/admit/attention.h"
#include "session/join/join_world/admit/created.h"
#include "session/join/join_world/admit/path.h"
#include "session/join/join_world/admit/flight.h"
#include "session/join/join_world/admit/route.h"
#include "session/join/join_world/admit/steer.h"
#include "session/join/join_world/admit/grav.h"
#include "session/join/join_world/admit/splm.h"
#include "session/join/join_world/admit/anit.h"
#include "session/join/join_world/admit/views.h"
#include "session/join/join_world/admit/world.h"
