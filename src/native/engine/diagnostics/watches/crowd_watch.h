/* Crowd watch: what X4's crowd simulation does with this client's own figure while a script walks it.
 * A scripted walk can stop in three places: the crowd is not stepped, the agent has no target, or the
 * crowd moves the agent and the controller does not take the step. The CROWD_WATCH row tells them apart.
 * Turn on: native_gate_crowd_watch = true, off by default. The pinned 9.00 build only.
 * Limits: one sample a step. It patches movePosition's entry and calls moveAlongSurface: diagnostic only.
 * History: docs/native/history/crowd_watch.md */

/* How it works.
 * Once a step, in slot 10 of a step frame with the simulation at rest, it reads the figure, its movement
 * controller, the nav helper that holds its crowd, and its crowd agent. time= stays when the crowd is not
 * stepped; target= and active= stay behind walking= when the agent has no target; agent= counts on while
 * the figure stands when the controller does not take the step. It also asks X4's moveAlongSurface again
 * with the update's inputs, and watches the update's own corridor move through movePosition's entry. */

/* Entry points (callers named).
 *   cwatch_arm(on)            presentation/render/lua/render_display_lua.h gate.crowd_watch, before the boot
 *   cwatch_sample()           presentation/render/render_display.h, slot 10 of a step frame
 *   cwatch_move_call(...)     called by X4's dtCrowd::update through the patched movePosition entry
 *   cwatch_status(out, size)  presentation/render/lua/render_display_lua.h gate.crowd_watch_status */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_crowd_watch   diagnostic, off: true (any other value refuses); refused on the hotfix build
 *   Stop reason: none. The movePosition site is best effort: site= says whether it is in, and why not.
 *   Status: cwatch_status, the CROWD_WATCH row (srow name crowd_watch_status); tests parse its first keys. */

/* Parts, in include order (each needs only the ones above it):
 *   diagnostics/watches/crowd_watch/move_site.h   the update's own corridor move, through its entry
 *   diagnostics/watches/crowd_watch/detour.h      a Detour polygon's flags, edges and corners
 *   diagnostics/watches/crowd_watch/sample.h      reset, arming, the helper lookup and the sample
 *   diagnostics/watches/crowd_watch/status.h      the CROWD_WATCH row */

#ifndef LOCKSTEP_CROWD_WATCH_H
#define LOCKSTEP_CROWD_WATCH_H

/* ---- X4 layout (the pinned 9.00 image) ---- */

#define CWATCH_CONTROLLER 0x200u /* Component: its movement controller */
#define CWATCH_CROWD_VTABLE 0x2ad0e30u /* U::CrowdAgentController */
#define CWATCH_CTL_NAV 0x80u /* the controller: the object whose interior nav helper holds the crowd */
#define CWATCH_ID 0x8u /* Component: its ID */
#define CWATCH_ATTENTION 0x1ecu
#define CWATCH_AGENT 0x420u /* NPC: its crowd agent's index (int32), -1 none */
#define CWATCH_BODY 0x5f0u /* NPC: its physics body record (made while X4's own player is on foot) */
#define CWATCH_CACHE 0x6cf21f8u /* AI::NavMeshCache * */
#define CWATCH_CACHE_MAP 0xd0u /* the helpers by object ID: the tree's head */
#define CWATCH_NODE_LEFT 0x8u
#define CWATCH_NODE_RIGHT 0x10u
#define CWATCH_NODE_KEY 0x20u
#define CWATCH_NODE_HELPER 0x28u
#define CWATCH_HELPER_CROWD 0x10u
#define CWATCH_HELPER_TIME 0x18u
#define CWATCH_AGENT_SIZE 0x270u
#define CWATCH_AGENT_TARGET 0x250u
#define CWATCH_AGENT_STATE 0x1u /* 0 invalid, 1 walking, 2 off-mesh */
#define CWATCH_AGENT_PARTIAL 0x2u
#define CWATCH_AGENT_AT 0x8u /* the corridor's place (3 floats) */
#define CWATCH_AGENT_NPATH 0x28u /* polygons on its path (int32) */
#define CWATCH_AGENT_NPOS 0x1a0u /* its place as integrated (3 floats) */
#define CWATCH_AGENT_VEL 0x1d0u /* its velocity (3 floats) */
#define CWATCH_AGENT_TREF 0x254u /* the target's polygon (uint32) */
#define CWATCH_AGENT_TPOS 0x258u /* the target's place (3 floats) */
#define CWATCH_DEPTH 64u /* the tree's depth at most */
#define CWATCH_AGENTS_MAX 4096 /* a crowd's agents at most (a read that says more is torn) */

/* ---- State ---- */

/* Arming (the probe's Lua thread) and the tests' stand-ins. */
static int cwatch_on;
static const char *cwatch_why = "off";
static unsigned char *(*cwatch_figure)(void); /* NULL: ffig_own_component (tests set their own) */
static const unsigned char *cwatch_cache_test; /* tests: the cache object in place of *CWATCH_CACHE */
static const void *cwatch_vtable_test; /* tests: the crowd controller's vtable */
/* The counts and the agent at the last sample: the MoveWorker in slot 10 writes, the status reads.
 * No lock. */
static uint64_t cwatch_samples, cwatch_figures, cwatch_walking, cwatch_helpers, cwatch_active, cwatch_target,
        cwatch_time_changes, cwatch_agent_changes, cwatch_torn, cwatch_nav_id;
static uint32_t cwatch_ctl_rva;
static int32_t cwatch_attention, cwatch_index;
static unsigned cwatch_state, cwatch_body, cwatch_span_first, cwatch_span_last;
static uint64_t cwatch_last_time;
static int cwatch_have_time, cwatch_have_agent;
static uint64_t cwatch_walk_state;
static unsigned cwatch_agent_state, cwatch_partial, cwatch_crowd_active;
static int32_t cwatch_npath, cwatch_crowd_size;
static uint32_t cwatch_tref;
static float cwatch_at[3], cwatch_npos[3], cwatch_vel[3], cwatch_tpos[3];
static unsigned char cwatch_agent_was[CWATCH_AGENT_SIZE];
/* The step's detail at the last sample: Detour's dt from the agent's own timers and the helper's clock, the
 * corridor's first polygons and the query filter (same writer). */
static double cwatch_htime, cwatch_hdt, cwatch_game, cwatch_gdt, cwatch_tls;
static float cwatch_topo, cwatch_replan, cwatch_dtopo, cwatch_dreplan;
static float cwatch_dvel[3], cwatch_nvel[3], cwatch_corner[3], cwatch_params[3];
static int32_t cwatch_ncorners, cwatch_nsegs, cwatch_nneis;
static unsigned cwatch_cflags, cwatch_uflags, cwatch_qf, cwatch_incl, cwatch_excl;
static uint32_t cwatch_path[2];
static int cwatch_inpoly;
static char cwatch_poly[2][24];
/* moveAlongSurface asked again at the sample with the update's inputs, under the helper's lock (try only). */
#define CWATCH_MOVE_ALONG 0x15138a0u
typedef uint32_t (*cwatch_mas_fn)(void *, uint32_t, const float *, const float *, const void *, float *,
                                  uint32_t *, int *, int);
static uint32_t cwatch_mas_status;
static float cwatch_mas_end[3], cwatch_mas_res[3];
static int cwatch_mas_n, cwatch_mas_asked;
static uint32_t cwatch_mas_vis[4];
static char cwatch_verts[160];
static cwatch_mas_fn cwatch_mas_test;
/* The update's own corridor move (pinned 9.00 only): the patched entry, the stub page, and the last call for
 * the watched agent, written by the thread that steps the crowd. */
#define CWATCH_MOVE_POS 0x151c320u
#define CWATCH_UPDATE 0x151a710u
#define CWATCH_UPDATE_SHA "02d8d155dc19a8b9ac61373ff0d7b52cb36c50bbaf79392851fbc0abad7349c8"
#define CWATCH_MOVE_POS_SHA "6382b84779e2fdd7dce2167026efb0c80cb859f23bab938d0a4efabae64ce75f"
typedef uint64_t (*cwatch_mp_fn)(void *, float *, void *, void *);
static unsigned char *cwatch_page;
static unsigned char cwatch_site_patched[5];
static int cwatch_site_in, cwatch_site_tried, cwatch_site_why;
static unsigned char *volatile cwatch_agent_at; /* the watched agent (the last sample's), NULL none */
static volatile LONG64 cwatch_mp_calls, cwatch_mp_mine, cwatch_mp_fail, cwatch_mp_stuck;
static float cwatch_mp_in[3], cwatch_mp_before[3], cwatch_mp_after[3];
static uint64_t cwatch_mp_answer;
static uint64_t cwatch_mp_tick;

#include "diagnostics/watches/crowd_watch/move_site.h"
#include "diagnostics/watches/crowd_watch/detour.h"
#include "diagnostics/watches/crowd_watch/sample.h"
#include "diagnostics/watches/crowd_watch/status.h"
#endif
