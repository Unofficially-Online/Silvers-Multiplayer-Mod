/* Gate: the lockstep gate DLL, one translation unit: it holds each X4 frame until the relay admits the step.
 * The gate redirects X4's FrameTick call, sends this client's report and waits for the relay's permit.
 * The permit carries every client's inputs; the step then runs with dt = 1/hz. Every module is included here.
 * Turn on: the session probe calls gate.boot (snapshot and join sessions) or gate.start.
 * Limits: X4 9.00 and its hotfix only; X4's code changes in memory only, never on disk.
 * History: docs/native/history/gate.md */

/* How it works.
 * X4's main loop calls FrameTick once a frame, after it has joined the MoveWorker thread. The gate rewrites
 * that call to its thunk page, which jumps to gate_tick. gate_tick runs the modules' checks, sends this
 * client's report (tick, clocks, digest, proposal) and waits for the permit of the next step. Only then does
 * X4's FrameTick run, with the fixed dt. A failed check or wait stops the gate: finish() puts X4's bytes back
 * and X4 runs on alone. */

/* Entry points.
 *   luaopen_x4lan_gate(L)       the probe's require: X4's Lua functions resolved, every gate.* method listed
 *   lua_boot(L)                 gate.boot: snapshot sessions; fixed dt, boot phases, the options' modules
 *   lua_start(L)                gate.start: the start without the boot (sessions without a snapshot)
 *   lua_load_requested(L)       gate.load_requested: the boot's save load was asked for (phase 0 to 1)
 *   gate_tick(frame, loading)   called by X4 through the thunk: one main-thread frame, held until its permit
 *   path_release(...)           called by X4 through the thunk: the pathing pass's release, joined serially
 *   finish(reason)              every failed check or wait, gate.stop, X4's quit: the stop
 *   x4gate_*                    the exported C API (core/gate_exports.h): start, wire, report, poll, stop
 *   hash_ok, read_local, sample_read   every module: pins and reads that see X4's original bytes
 *   DllMain                     the process's exit: the crash note's last line */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_tick_hz         30 (core/tick.h; the gate's own default is 60): the dt written into X4
 *   native_gate_fast_reads      default on: read_local by a guarded copy instead of a system call
 *   native_gate_play_mode       on in real games (tools/build_play_overlay.py, not with --full-logs): no
 *                               observer row tables; excluded from the defaults
 *   native_gate_relay_host      session key: the relay's IPv4 address (gate.relay_host); loopback without it
 *   native_gate_check_turns     measurement: the ten heaviest checks at every Nth tick (1..64; 16 without it)
 *   native_gate_overhead_off    measurement: {checks=N} runs all per-tick checks on every Nth tick only
 *   boot options                gate.boot's mask: one bit per keyed module (the probe's native_gate_*_rng,
 *                               _diag and _refresh keys, most on by default); lua_boot checks their needs
 * Stops: 1..99 are the gate core's (docs/LOCKSTEP-REGISTRY.txt section 4): 1 relay stop, 2 not the main
 * thread or loading, 3 a site lost (gate.unowned names it), 4 dt or report tick, 5 clock drift, 6 window
 * closed, 7 relay timeout, 8 socket, 10..21 and 27 start refused, 22..25 serial pathing pass,
 * 26 boot timeout. */

/* ---- System headers, and the modules every later one needs first ---- */

/* the gate's unit: a Rust module's shell takes its C symbols from it (x4/rust_imports.h) */
#define X4_GATE_UNIT 1
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "diagnostics/mem_count.h"   /* first: the counting malloc/free/VirtualAlloc wrappers */
#include "x4/code_protect.h" /* then every VirtualProtect: a page that runs code keeps that right */
#include "diagnostics/status_builder.h" /* status rows field by field, for every module below */
#include "core/net/wire.h"
#ifdef X4LAN_GATE_TEST /* a test program: what its tests do not reach is dropped before the optimizer */
#define GATE_EXPORT __attribute__((unused)) static
#else
#define GATE_EXPORT __declspec(dllexport)
#endif

/* ---- The gate's state: the frame call, the counters, the session (core/gate/state.h) ---- */

#include "core/gate/state.h"
#include "core/gate/gate.h" /* the Rust switch of the ported parts (X4MP_RUST_GATE) */

/* ---- The X4 library (it needs image and thunk) ---- */

#include "x4/builds.h"
#include "x4/x4.h" /* the X4 library: value handles, getters, named X4 functions */
#include "x4/thunk_page.h"
#include "x4/thunk_unwind.h"

/* ---- The wire: peer links, the pair protocol (its state: core/gate/state.h) ---- */

static void peer_close(void); /* opt-in peer links (core/net/peer.h): their socket closes with the relay's */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (answers_get) */
static int wire_pair(void) {
    return wire_version == 2 && wire_clients == 2;
}
#endif

/* ---- Check turns ---- */

enum {
    CHECK_TURN_SINIT,
    CHECK_TURN_TZ,
    CHECK_TURN_VIEW,
    CHECK_TURN_MT,
    CHECK_TURN_RC,
    CHECK_TURN_XRCP,
    CHECK_TURN_OC,
    CHECK_TURN_SORDER,
    CHECK_TURN_NOCT,
    CHECK_TURN_NMESH,
    CHECK_TURN_COUNT
};
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (answers_get) */
static int check_turn(unsigned k) {
    return gate_check_turns <= 1 || (gate_check_calls + k) % gate_check_turns == 0;
}
#endif
/* determinism/flight/solver_init.h: its 2,299 sites, its windows 16 a tick as before */
#define SINIT_OWNED_DUE check_turn(CHECK_TURN_SINIT)

/* ---- The serial pathing pass ---- */

enum {
    PATH_THREAD_NONE,
    PATH_THREAD_MOVEWORKER,
    PATH_THREAD_MAIN,
    PATH_THREAD_PASS,
    PATH_THREAD_OTHER
};
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (answers_get) */
static unsigned path_thread_class(void) {
    DWORD id = GetCurrentThreadId();
    if (id == ui_thread) {
        return PATH_THREAD_MOVEWORKER;
    }
    if (id == main_thread) {
        return PATH_THREAD_MAIN;
    }
    return InterlockedCompareExchange(&path_pass_open, 0, 0) ? PATH_THREAD_PASS : PATH_THREAD_OTHER;
}
static const char *path_thread_name(unsigned c) {
    static const char *const names[] = {"none", "moveworker", "main", "pass", "other"};
    return c < sizeof(names) / sizeof(*names) ? names[c] : "?";
}
#endif
/* ---- Snapshot boot ---- */

static ULONGLONG boot_limit_ms(void);

/* ---- Modules: the gate's own helpers and the step rate ---- */

#include "core/gate_common.h"
#include "diagnostics/status_row.h" /* a status row that does not fit: cut, marked, counted, never nil */
#include "x4/unwind.h"
/* The dynamic step rate's switch (core/tick_rate.h): the presentation modules' hook, below gate_step. */
static void gate_rate_switched(unsigned from, unsigned to);
#define TRATE_SWITCHED(from, to) gate_rate_switched(from, to)
#include "core/tick.h"

/* ---- Forward declarations: the presentation modules the frame calls (included after it) ---- */

/* Render-only frames (presentation/render/render_frames.h): open for one render-only FrameTick. */
static BOOL rf_path_release(HANDLE semaphore, LONG count, LPLONG previous);
static void rf_worker_end(void);
static void rf_slot10_done(int64_t ticks);
static void rf_restore(void);
enum {
    RMID_PRESENT_STEP,
    RMID_PRESENT_RENDER,
    RMID_PRESENT_MID
};
static void rmid_after_join(void);
static void rmid_restore(void);
static void rmid_present_mark(int kind);
/* The map and the fullscreen menus in the extra frames (presentation/ui/ui_frames.h). */
static void uif_step_note(void);
static void uif_restore(void);
static void rmid_step_begin(int64_t at);
static void rmid_draw_due(
        int force); /* a midstep picture whose step ended before its due time: drawn by the gate's waits (main thread) */
static void rdisp_restore(void);
/* The own-ship predictor's clearance test of the camera zone's large objects (render_display.h). */
static int rdisp_clear_of(const unsigned char *zone, const void *self, const double at[3], double lead);
static void rradar_restore(void);
static void rshot_restore(void);
static void rahead_restore(void);
static void rfoot_restore(void);
static void fpred_restore(void); /* players/on_foot/foot_predict.h */

/* ---- Pins: X4's original bytes, kept passes, hash_ok ---- */

#include "core/gate/pins.h"

/* ---- Verify X4 ---- */

#include "core/gate/verify.h"

/* ---- The gate's own patch sites: the frame call, the pathing release, the fixed dt ---- */

#include "core/gate/sites.h"

/* ---- Modules, in dependency order (each needs only what is above it) ---- */

/* Shared guarded native identities; pointer reuse alone is never identity. */
#include "determinism/creation/registry.h"
#include "determinism/creation/registry_fixture.h"
static void snapshot_import_capture(void *, uint64_t, uint64_t);
static void portable_import_capture(void *, uint64_t, uint64_t);
/* Hot join (session/join/join.h): the joiner's import maps the save's IDs to the session's portable keys. */
static int join_import_active(void);
static uint64_t join_tick_base(
        void); /* a joiner's session tick T after its admission, else 0 (the snapshot fixture binds there) */
static int join_import(uint64_t saved, uint64_t runtime, uint64_t *portable);
static void
join_ids_imported(void *object,
                  uint64_t saved); /* session/join/join_ids.h: a saved object's ID against the save's */
static int join_unsealed_ok(uint64_t source);
#define JOIN_UNSEALED_OK(source) join_unsealed_ok(source)
static void snapshot_nav_observe(unsigned, const void *);
static int read_local(const void *, void *, size_t);
static int sample_read(const void *, void *, size_t);
static int hex_words(char *, size_t, const uint32_t *, unsigned);
#include "core/seed.h"
#include "determinism/creation/world_identity.h"
#include "determinism/random/actor_all.h"
#include "determinism/flight/flight.h"
#include "determinism/scripts/ai.h"
#include "determinism/scripts/interrupt.h"
#include "core/timer_resolution.h"
#include "core/cpu_home.h" /* the cores with the large L3 cache (native_gate_cpu_home) */
#include "determinism/scripts/md/script_rng_hooks.h"
#include "determinism/scripts/md/script_rng_md.h"
#include "session/boot_hold.h"
#include "determinism/scripts/md/md_resume_rng.h"
#include "determinism/scripts/find_order.h"
#include "determinism/random/region_rng.h"
#include "determinism/scripts/radar/radar.h"
#include "determinism/scripts/radar/gravidar_wide.h"
#include "determinism/scripts/radar/gravidar_posts.h"
#include "determinism/scripts/radar/gravidar.h"
/* Slots 2..N's PlayerControllers have a private vtable copy (players/slots/pilot_slots.h): readers map it. */
static uintptr_t pslot_canonical_vtable(uintptr_t vtable);
static int pslot_vtable_is_copy(uintptr_t vtable);
#include "determinism/navigation/agent.h"
#include "determinism/flight/spline.h"
#include "determinism/random/ship.h"
#include "determinism/physics/weapon.h"
#include "diagnostics/traces/params_trace.h"
#include "determinism/navigation/nav.h"
#include "determinism/navigation/nav_cadence.h"
#include "determinism/navigation/nav_player.h"
#include "presentation/ui/ship_sound.h"
#include "determinism/random/move_rng.h"
#include "players/player_timer.h"
#include "determinism/scripts/hazard_check.h" /* the hazard check and warning on the tick grid */
#include "determinism/random/warp_rng.h"
#include "determinism/navigation/tempzone_order.h"
#include "determinism/physics/shield_state.h"
#include "determinism/flight/dock.h"
#include "determinism/physics/damage.h"
#include "determinism/physics/contact.h"
#include "diagnostics/traces/velocity.h"
#include "determinism/physics/body.h"
#include "determinism/physics/body_mass.h"
#include "determinism/physics/shape.h"
#include "determinism/physics/bullet.h"
#include "determinism/physics/bullet_cadence.h"
#include "determinism/scripts/npc/speak_timer.h"
#include "presentation/ui/speech_clock.h"
#include "determinism/random/death.h"
#include "determinism/physics/mass.h"
#include "determinism/attention/attention.h"
#include "session/world_hash.h"
#include "determinism/creation/world_created.h"
#include "determinism/creation/runtime_ids.h"
#include "determinism/scripts/world_wait.h"
#include "session/snapshot_fixture.h"
#include "diagnostics/traces/request.h"
#include "determinism/creation/registry_native.h"
#include "determinism/creation/registry_raw.h"
#include "determinism/creation/registry_origin_identity.h"
#include "determinism/creation/registry_origin.h"
#include "determinism/creation/registry_md.h"
#include "determinism/random/spawn_rng.h"
#include "diagnostics/traces/creation_trace.h"
#include "core/net/portable_windows.h"
#include "determinism/float/rotation_win.h"
#include "core/net/portable_transport.h"
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (answers_get, prefixes_verify) */
/* The portable wire has its own startup bound. */
static ULONGLONG boot_limit_ms(void) {
    return portable_wire_enabled ? portable_wire_startup_ms : BOOT_LIMIT_MS;
}
/* The world hash's two navigation entries (session/world_hash/items.h): X4's bytes or our thunk's jump. */
static int world_nav_live_prefixes(void) {
    static const unsigned char original[8] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c};
    const unsigned sites[2] = {0xea4c00, 0xe85360}, dispatch[2] = {2848, 3360};
    for (unsigned i = 0; i < 2; i++) {
        unsigned char prefix[8];
        int32_t displacement;
        if (!read_local(X4P(sites[i]), prefix, sizeof(prefix))) {
            return 0;
        }
        if (!memcmp(prefix, original, sizeof(prefix))) {
            continue;
        }
        if (!thunk || prefix[0] != 0xe9 || memcmp(prefix + 5, original + 5, 3)) {
            return 0;
        }
        memcpy(&displacement, prefix + 1, 4);
        if ((uintptr_t)(X4P(sites[i]) + 5) + (intptr_t)displacement != (uintptr_t)(thunk + dispatch[i])) {
            return 0;
        }
        if (i) {
            if (!thunk_slot_ready(3328)) {
                return 0;
            }
        } else {
            return 0; /* site 0 had only the removed transition module's hook */
        }
    }
    return 1;
}
#endif

/* ---- Modules: navigation, the players' slots, presentation ---- */

#include "determinism/random/creation_rng.h"
#include "determinism/creation/registry_creation.h"
#include "determinism/navigation/path_determinism.h"
#include "determinism/navigation/travel_determinism.h"
#include "determinism/navigation/travel_snapshot.h"
#include "determinism/navigation/path_parallel.h" /* pathing batches in parallel, deterministically */
#include "determinism/scripts/command_order.h"
#include "determinism/random/event_rng.h"
#include "determinism/scripts/event_order.h"
#include "determinism/scripts/radar/gravidar_round_robin.h"
#include "presentation/render/render_rng.h"
#include "diagnostics/census/border_census.h" /* what crosses a sector border between scripts */
#include "players/input/pilot_inputs.h"
#include "players/input/pilot_predict.h"
#include "determinism/physics/hit_native.h"
#include "players/slots/pilot_fire.h"
#include "players/slots/virtual_players.h"
#include "players/slots/pilot_slots.h"
#include "players/slots/pilot_present.h"
#include "presentation/ui/ship_open.h" /* slot k's hull muffles no sound around its pilot */
#include "presentation/ui/speech_local.h" /* spoken lines per client, none in a join's catch-up */
#include "players/slots/pilot_death.h"
#include "determinism/random/swarm_seed.h" /* swarm missiles in the same formation on every client */
#include "determinism/physics/zone_pending.h" /* the frame's pending physics work on every frame */
#include "diagnostics/watches/anark_watch.h" /* diagnostic: the UI step's Anark scenes by name and time */
#include "determinism/threads/area_jobs.h" /* a sector's resource area job runs at the tick of its request */
#include "players/on_foot/pilot_foot_body.h" /* slots 2..N in the world tree at their seats */
#include "players/on_foot/pilot_foot_transport.h" /* slots 2..N take X4's transporter */
#include "players/on_foot/foot_figure.h" /* a client does not draw its own stand-in figure */
#include "diagnostics/watches/crowd_watch.h" /* diagnostic: what X4's crowd does with that figure */
#include "presentation/ui/replay/ui_holds.h" /* a client's UI holds no temporary component */
#include "determinism/attention/view_events.h" /* a client's view key raises no simulated event */
#include "players/on_foot/pilot_foot_slots.h" /* slots 2..N get up and walk (native_gate_pilot_foot_slots) */
#include "players/slots/pilot_helm.h" /* the ship's NPC pilot at their seats, as at X4's own */
#include "players/on_foot/pilot_foot_doors.h" /* X4's doors open for slots 2..N on foot */
#include "players/on_foot/pilot_foot_agent.h" /* a slot's player keeps its own crowd agent */
#include "players/on_foot/pilot_foot_people.h" /* people clickable by slots 2..N on foot */
#include "players/slots/pilot_teleport.h" /* X4's move of a player on foot to its ship's bridge, slots 2..N */
#include "players/slots/pilot_start.h" /* a continued session's slots where they were saved */
#include "players/slots/pilot_join.h" /* a join save inside the window: bodies off around it, P_k's IDs */
#include "presentation/render/own_predict.h"
#include "determinism/flight/own_solver.h" /* the own ship flown ahead by X4's own solver on a private copy */
#include "diagnostics/crash_note.h"
#include "players/player_gone.h" /* no player flush into X4's gone player at the world's teardown */
#include "determinism/attention/cutscene_ready.h"
#include "presentation/ui/replay/ui_replay.h"
#include "players/input/pilot_early.h" /* records and UI events applied in the step their inputs arrive in */
#include "players/input/pilot_fresh.h" /* the steering cursor read again right before its report */
#include "presentation/ui/scan_long.h" /* long-range scan for every slot */
#include "presentation/ui/scan_mode.h" /* scan mode for every slot */
#include "session/seta.h" /* SETA for every player: the speed when everybody asks (native_gate_seta) */
#include "presentation/render/parked.h" /* a parked host draws nothing (native_gate_parked) */
#include "players/slots/pilot_join_modules.h" /* the join inside the window: the per-slot modules at T */
#include "determinism/attention/view_points/view_points.h"
#include "presentation/ui/input_feedback.h" /* X4's input feedback for the player whose input it is */
#include "determinism/navigation/highway_players.h" /* every player's own superhighway */
#include "determinism/flight/dock_store.h" /* a docked ship with any player aboard stays on its pad */
#include "players/slots/pilot_travel.h" /* players 2..N's travel drive tells its player */
#include "determinism/attention/ship_bodies.h" /* ships have physics bodies near every player */
#include "determinism/navigation/gate_sweep.h" /* a ship that passes a gate between two steps goes through */
#include "players/slots/turret_assist.h" /* a player 2..N ship's turrets take that player's target */
#include "determinism/random/turret_boot.h" /* no turret weapon-mode update before the first admitted step */
#include "presentation/ui/hud_weapons.h" /* the HUD's active weapons by X4's group rule for every player */
#include "players/slots/pilot_bomb.h" /* the suit's bomb launcher of every player by its record */
#include "presentation/render/anim_clock.h" /* an animation goes on when its stages ended, on every client */
#include "players/slots/cover_slots.h" /* every player's cover (disguise) and ship stance */
#include "presentation/render/anim_listeners.h" /* animation listeners served by the simulation only */
#include "determinism/scripts/timed_sweep.h" /* timed influences are swept by the simulation alone */
#include "presentation/ui/map_specs.h" /* a client's map and radar publish no view cache of their own */
#include "presentation/ui/local_audio.h" /* music and the collect sound of this client's own player */
#include "players/slots/pilot_collect.h" /* what a slot's ship picks up (deployables) in its scope */
#include "players/camera/fpc_base.h" /* the canonical player's eye base is its seat on every client */
#include "presentation/render/head_own.h" /* the cockpit head is this client's own player's */
#include "presentation/ui/undock_screen.h" /* an undock's UI events on the undocking player's screen only */
#include "determinism/navigation/tempzone_local.h" /* a temporary zone is the simulation's alone */
#include "players/factions/faction_present.h" /* a player's own faction as the player faction on its screen */
#include "players/factions/company_accounts.h" /* a player's own company keeps its ships' income */
#include "presentation/render/escort_present.h" /* a player's escorts drawn in the player's colour */
#include "presentation/ui/menus/order_drag.h" /* an order dragged on the map drawn at its player's mouse */
#include "determinism/attention/hybrid.h" /* hybrid sectors, slice H1 (native_gate_hybrid, default off) */
#include "diagnostics/census/sample_profile.h"
#include "diagnostics/census/attention_census.h" /* what the universe holds at each attention level */
#include "determinism/physics/mass_traffic.h"
#include "diagnostics/watches/step_watch.h" /* STEP_HANG lines when X4 holds the main thread 2 s or longer */
#include "determinism/attention/region_camera.h"
#include "determinism/physics/weapon_fire.h"
#include "determinism/random/engine_rng.h"
#include "players/slots/pilot_attack.h" /* slot k's attacks are its player's (armed with the fire lease) */
#include "players/factions/faction_notices.h" /* a company notice about player k's ship is player k's */
#include "determinism/random/build_rng.h"
#include "diagnostics/census/supply_rows.h"
#include "presentation/ui/replay/ui_lazy.h"
#include "presentation/ui/replay/ui_exports.h"
#include "session/userdata.h" /* the profile userdata: one canonical table, the UI's writes local */
#include "diagnostics/census/supply_wants.h"
#include "determinism/scripts/loadout_order.h"
#include "determinism/scripts/order_canon.h"
#include "determinism/scripts/pick_order.h"
#include "determinism/creation/macro_arena.h"
#include "diagnostics/census/build_rows.h"
#include "determinism/random/economy_load.h"
#include "diagnostics/watches/motion_watch.h"
#include "determinism/scripts/engine_event.h" /* engine refresh kept when a ship's controls change hands */

/* ---- The step trace's X4 sites (diagnostics/traces/step_trace.h; diagnostic) ---- */

/* The FR labels name the trace's parts in that file. */
#define ST_SLOT 0x2c4f680u /* slot 14 of U::Path::LinearFlightControlModel's vtable 0x2c4f610 */
#define ST_STEP 0xeb27c0u
#define ST_MODEL_AGENT 0x10
#define ST_AGENT_OWNER 0xef0
#define ST_AGENT_POSE 0xad0 /* the two pathing state banks ([NavigationController+0x30]; Linux +0xaf0) */
#define ST_BANK_READ (X4P(0x38f4ee4u))
#define ST_BANK_WRITE (X4P(0x2f4b6f4u))
/* FR8 (diagnostics/traces/step_chain_win.h), then FR17's two, FR18's two, FR20's five, FR21's eleven,
 * FR24's two, FR25's five */
#define ST_CHAIN_SITE_COUNT 33u
/* FR25: a gate's stack pointer lies on this thread's stack. */
#define ST_SP_STACK_OK(a)                                        \
    ((a) >= (uintptr_t)((NT_TIB *)NtCurrentTeb())->StackLimit && \
     (a) < (uintptr_t)((NT_TIB *)NtCurrentTeb())->StackBase)
/* FR18: a path point's reference object runtime id (+0x18 its sub id, +0x20 the offset mat4) */
#define ST_PT_REF 0x10
/* FR20: rcx from, rdx inout mat4, r8 to, r9 0 (pinned in diagnostics/traces/step_chain_win.h) */
#define ST_HIER (X4P(0x3dde10u))
/* FR19: the Linear model's SetTarget slot (vtable 0x2c4f610 +0x18; 0x2c4f628 -> 0xeaf620, pinned), its
 * target, the agent's path point pointer. */
#define ST_SG_SLOT 0x2c4f628u
#define ST_SG_FN 0xeaf620u
#define ST_SG_SIZE 0x31u
#define ST_SG_SHA "0d2c642e7809f6d293ce4b5bcaee47a8443e49fb4ab7c644df2b8f0a0f475e73"
#define ST_MODEL_TARGET 0x20
#define ST_AGENT_POINT 0x6a8
/* FR9: Math::CompositeSpline<5> (vtable 0x2b6c6d0), built by 0xeb1e60 at 0xeb2ab2 */
#define ST_MODEL_SPLINE 0xe0
/* FR21: the Highway's point map, U::Highway's vtable 0x2b091e0 +0x1520 -> 0x5f6480 (the only slot holding it;
 * pinned to its ret 0x5f6a11), its spline at +0x608 (Linux +0x5e8). */
#define ST_HW_SLOT 0x2b0a700u
#define ST_HW_FN 0x5f6480u
#define ST_HW_SIZE 0x592u
#define ST_HW_SHA "534a95378e34c68c279998a60d78a4f3ca5574ba8379787de3c22651f65396d6"
#define ST_HW_SPLINE 0x608
#include "diagnostics/traces/step_trace.h"
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (entries_swap) */
/* The trace's vtable slots, swapped by compare-and-swap. */
static int st_slot_swap(void *expected, void *value) {
    unsigned char *p = X4P(ST_SLOT);
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
static int st_hw_swap(void *expected, void *value) {
    unsigned char *p = X4P(ST_HW_SLOT);
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
static int st_sg_swap(void *expected, void *value) {
    unsigned char *p = X4P(ST_SG_SLOT);
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
#endif
#include "diagnostics/traces/step_chain_win.h"
/* The flight parameter refresh recomputed next to native (determinism/float/fp_redirect.h; default off). */
#include "determinism/float/fp_redirect_win.h"

/* ---- Function coverage: the Windows side (diagnostics/census/coverage.h; diagnostic) ---- */

#include "core/gate/coverage_entry.h"
#include "diagnostics/census/coverage.h"
#include "core/gate/coverage_win.h"

/* ---- Modules: watches, ordering, navigation meshes, floating point ---- */

#include "diagnostics/traces/physics_trace.h"
#include "determinism/physics/shape_order.h"
#include "determinism/physics/island_order.h" /* island contacts solved in portable order */
#include "determinism/scripts/radar/gravidar_shadow.h" /* the Gravidar pass beside the pathing pass */
#include "determinism/flight/solver_init.h" /* every motion solver starts from zero bytes */
#include "diagnostics/traces/fit_rows.h" /* the Steering flight integration's calls */
#include "diagnostics/traces/fit_trace_win.h"
#include "determinism/physics/contact_orient.h" /* contact pairs' bodies in portable order */
#include "determinism/navigation/nav_octree.h"
#include "determinism/navigation/nav_mesh.h"
#include "presentation/render/character_play.h"
#include "determinism/random/present_rng.h" /* a client's own effects draw from a private word */
#include "determinism/scripts/radar/gravidar_digest.h"
#include "determinism/scripts/radar/gravidar_deadlines.h"
#include "determinism/float/portable_math.h"
#include "determinism/flight/safe_pos_order.h"
#include "diagnostics/watches/nav_refresh_watch.h"
#include "determinism/navigation/path_pass.h" /* RunPass's walks over every agent on the pass's threads */
#include "determinism/navigation/path_stamp.h" /* the navigation stamps' walk beside the waits */
#include "determinism/scripts/radar/gravidar_players.h" /* every player's sector in every radar pass */
#include "determinism/scripts/radar/gravidar_turn.h" /* the radar's slower turn without a player */
#include "determinism/physics/impulse.h"
#include "diagnostics/watches/spline_calc_watch.h"
#include "determinism/navigation/nav_search.h" /* the nav graph search stops after a count of its steps */
#include "determinism/float/exact_reciprocal.h"
#include "determinism/float/fp_env.h"
#include "determinism/flight/near_solver.h" /* a measurement: AI ships flown ahead on our own thread */
#include "determinism/float/decimal.h"
#include "determinism/navigation/path_budget.h"
#include "determinism/threads/worker_layout.h" /* pathing batches and Jolt laid out as for W workers */
#include "determinism/navigation/path_transforms.h"
#include "determinism/physics/body_pose.h"
#include "presentation/ui/map_fresh.h" /* the places every player's map shows, refreshed alike */
#include "determinism/scripts/radar/radar_walk.h" /* the radar scan fetches its next objects ahead */
#include "presentation/render/texture_find.h" /* the UI finds a texture where it found it last */
#include "determinism/physics/physics_calls.h" /* X4's physics without two needless system calls */
#include "determinism/threads/traffic_signal.h" /* no signal of a reader lock nobody waits for */
#include "core/scope_flags.h" /* the frame thread's scope flags: fewer stack walks, the same answers */

/* ---- The original-byte view: every module's code patch, undone in a copy ---- */

#include "core/gate/view.h"

/* ---- The relay link's end, and the sites the gate owns ---- */

#include "core/gate/owned.h"

/* ---- The stop ---- */

static void join_jobinit_restore(void); /* session/join/join.h: a version 13 joiner's JobEngine::Init call */
static void join_bootev_restore(void); /* session/join/join.h: a version 13 joiner's boot event passes */
static void
join_pcf_restore(void); /* session/join/join.h: the keep-stamps hold's PropagateCacheFlags sites */
static void join_fmt_restore(void); /* session/join/join_precise.h: the full-precision join save */
static void join_parse_restore(void);
static void join_sref_restore(void); /* session/join/join_sref.h: the <ref> writers' and readers' calls */
static void join_ids_restore(void); /* session/join/join_ids.h */
#include "session/leave.h" /* X4 ends the game: the gate stops first, the relay hears it */
#include "core/gate/finish.h"

/* ---- The frame: X4's FrameTick and the pathing pass's release ---- */

#include "core/gate/frame.h"

/* ---- Closing the window while the gate waits ---- */

/* A close waiting in the queue while the gate holds the main thread: the waits stop (6), X4 closes as ever.
 * WM_QUIT, WM_CLOSE, the taskbar's Close, a click on the close button, Alt+F4; peeked, never removed. */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (closes_find) */
static int closed_window(void) {
    MSG m;
    if (PeekMessageW(&m, NULL, WM_QUIT, WM_QUIT, PM_NOREMOVE) ||
        PeekMessageW(&m, NULL, WM_CLOSE, WM_CLOSE, PM_NOREMOVE)) {
        return 1;
    }
    if (PeekMessageW(&m, NULL, WM_SYSCOMMAND, WM_SYSCOMMAND, PM_NOREMOVE) &&
        (m.wParam & 0xfff0u) == SC_CLOSE) {
        return 1;
    }
    if (PeekMessageW(&m, NULL, WM_NCLBUTTONUP, WM_NCLBUTTONUP, PM_NOREMOVE) && m.wParam == HTCLOSE &&
        PeekMessageW(&m, NULL, WM_NCLBUTTONDOWN, WM_NCLBUTTONDOWN, PM_NOREMOVE) && m.wParam == HTCLOSE) {
        return 1;
    }
    for (UINT key = WM_SYSKEYDOWN; key <= WM_SYSKEYUP; key++) {
        if (PeekMessageW(&m, NULL, key, key, PM_NOREMOVE) && m.wParam == VK_F4 && (m.lParam & (1 << 29))) {
            return 1;
        }
    }
    return 0;
}
#endif

/* ---- Modules: frame timing, the wire's protocol 4, the presentation's frames ---- */

#include "core/gate_timing.h"
#include "core/net/wire_crypto_gate.h"
#define LOOKAHEAD_WITH_PILOT 1 /* protocol 4 drops reach the pilot modules (pilot_drop_note) */
#include "core/net/lookahead.h"
#include "presentation/render/render_frames.h"
#include "presentation/render/render_display.h"
#include "presentation/render/render_radar.h"
#include "presentation/render/render_ahead.h" /* the ships around the own one drawn ahead as it is */
#include "presentation/render/render_shots.h"
#include "presentation/render/render_foot.h"
#include "players/on_foot/foot_predict.h" /* the own walk answers its keys and the mouse at once */
#include "presentation/render/render_midstep.h"
#include "presentation/render/render_smooth.h" /* what moves on screen frame by frame */
#include "presentation/ui/ui_frames.h" /* the map and the fullscreen menus in every drawn frame */

/* ---- The dynamic step rate's hooks (core/tick_rate.h) ---- */

/* The rate switched (trate_step, main thread, before FrameTick): the display clock's means scale by the
 * periods' ratio and the prediction models take the new step. Nothing of the simulation changes here. */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (rates_compute) */
static void gate_rate_switched(unsigned from, unsigned to) {
    if (!from || !to) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        volatile LONG64 *v = i == 0 ? &rmid_period : i == 1 ? &rmid_unit : &rmid_unit_gap;
        const int64_t was = InterlockedCompareExchange64(v, 0, 0);
        if (was > 0) {
            InterlockedExchange64(v, was * (int64_t)from / (int64_t)to);
        }
    }
    for (unsigned i = 0; i < RMID_PHASES; i++) {
        rmid_period_ph[i] = rmid_period_ph[i] * (int64_t)from / (int64_t)to;
        rmid_unit_ph[i] = rmid_unit_ph[i] * (int64_t)from / (int64_t)to;
    }
    {
        const int64_t cur = InterlockedCompareExchange64(&rmid_period_cur, 0, 0);
        if (cur > 0) {
            InterlockedExchange64(&rmid_period_cur, cur * (int64_t)from / (int64_t)to);
        }
    }
    opred_rate_switched(from, to);
    predict_rate_switched(from, to);
}
/* The rate's load: what one more drawn frame takes here (us): a render-only or a midstep frame. */
static uint64_t gate_rate_frame_us(void) {
    if (!rf_fps || park_armed || !InterlockedCompareExchange(&rf_ready_flag, 0, 0)) {
        return 0;
    }
    const uint64_t gap = rf_frames && rf_estimate > 0 ? rf_us(rf_estimate) + RF_MARGIN_US : 0,
                   mid = rmid_estimate > 0 ? rf_us(rmid_estimate) : 0;
    return gap > mid ? gap : mid ? mid : RMID_COST_US;
}
#endif

/* ---- Modules: the display clock and its watches ---- */

#include "diagnostics/watches/map_watch.h" /* diagnostic: the map and the player camera, one row a step */
#include "presentation/render/display_clock.h" /* the display clock for named draws */
#include "diagnostics/watches/fx_clock.h" /* diagnostic: the clocks and effects of each drawn frame */

/* ---- The step ---- */

#include "core/gate/step.h"

/* ---- Modules: protocol 5, hot join, periodic saves ---- */

/* Protocol 5 (opt-in): the relay chooses the window; the plan's pilot delay is adopted before tick 1. */
#define ADAPT_WITH_PILOT 1
#include "core/net/adaptive.h"
#include "session/join/join.h" /* hot join: join save, side table and gate state */
#include "session/periodic_save.h" /* every client saves at the same tick boundaries */
#include "players/factions/research_owner.h" /* research per faction: a finished module credits its owner */
#include "session/join/join_passes.h" /* hot join: the joiner's pass of T at its admission */
#include "session/join/join_pctl.h" /* hot join: X4's own PlayerController's values at T */

/* ---- Hot join's answers for earlier modules ---- */

#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (answers_get) */
/* players/input/pilot_inputs.h: a joiner before its handover (no handover yet, or this tick before it). */
static int join_catching_up(void) {
    return join_rx.based && (join_rx.handover == UINT64_MAX || stats.issued < join_rx.handover);
}
/* players/slots/pilot_join.h: the IDs the last join_ids_replay handed out, for its failure row. */
static uint64_t pjoin_replay_got(unsigned i) {
    return i < JOIN_IDS_REPLAY_MAX ? join_ids_replay_got[i] : 0;
}
/* players/slots/pilot_join.h: on a joiner, the value of a line "name=value" of its package's LUA section.
 * NUL-terminated into out; 0 when there is none or it does not fit. */
__attribute__((unused)) static int join_package_line(const char *name, char *out, size_t capacity) {
    const size_t len = strlen(name);
    if (!join_rx.based || !join_rx.t.lua || !len || !capacity) {
        return 0;
    }
    const char *p = join_rx.t.lua, *end = join_rx.t.lua + join_rx.t.lua_len;
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        if (!eol) {
            eol = end;
        }
        if ((size_t)(eol - p) > len && !memcmp(p, name, len) && p[len] == '=') {
            const size_t n = (size_t)(eol - p) - len - 1;
            if (n + 1 > capacity) {
                return 0;
            }
            memcpy(out, p + len + 1, n);
            out[n] = 0;
            return 1;
        }
        p = eol + 1;
    }
    return 0;
}
#endif

/* ---- The frame hook ---- */

#include "core/gate/tick_body.h"

/* ---- The thunk page ---- */

#include "x4/thunk_emit.h"
#include "core/gate/thunk_start.h"

/* ---- The C API, the Lua ABI, gate.start and gate.boot ---- */

#include "core/gate_exports.h"

#include "core/gate_lua_abi.h"
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (gates_start) */
/* gate.start(slot, port, token, timeout, digest, path options 0..3). */
static int lua_start(lua_State *L) {
    int result = x4gate_start((unsigned)p_lua_tonumber(L, 1), (unsigned)p_lua_tonumber(L, 2),
                              p_lua_tolstring(L, 3, NULL), (unsigned)p_lua_tonumber(L, 4),
                              p_lua_tolstring(L, 5, NULL));
    double options = p_lua_tonumber(L, 6);
    if (!result && options != 0 &&
        (options < 1 || options > 3 || floor(options) != options ||
         !enable_path_experiment((unsigned)options))) {
        finish(21);
        result = 21;
    }
    p_lua_pushnumber(L, result);
    return 1;
}
#endif
#include "core/gate_lua_wire.h"
#include "core/net/lua/adaptive_lua.h"
#include "core/lua/tick_rate_lua.h" /* gate.tick_dynamic, tick_test_load, tick_dynamic_status, tick_now */
#include "core/gate/boot.h"

/* ---- Lua methods: the gate's own, between the modules' lua/ files ---- */

#include "determinism/scripts/radar/gravidar_wide/gravidar_wide_lua.h"
#include "determinism/scripts/radar/lua/gravidar_posts_lua.h"
/* A Lua argument that is a whole number in 0..2^53: an index (unused when all its users are Rust). */
__attribute__((unused)) static int lua_index_arg(lua_State *L, int at, uint64_t *index) {
    double value = p_lua_tonumber(L, at);
    if (!isfinite(value) || value < 0 || value >= 9007199254740992.0 || floor(value) != value) {
        return 0;
    }
    *index = (uint64_t)value;
    return 1;
}
#include "core/gate_lua_misc.h"
#include "diagnostics/lua/mem_count_lua.h"
#include "presentation/ui/replay/ui_keys.h"
#include "presentation/render/render_frames/render_frames_lua.h"
#include "presentation/render/render_midstep/render_midstep_lua.h"
#include "presentation/ui/lua/ui_frames_lua.h"
#include "presentation/render/lua/display_clock_lua.h"
#include "diagnostics/watches/lua/fx_clock_lua.h"
#include "diagnostics/watches/lua/map_watch_lua.h"
#include "presentation/render/lua/render_display_lua.h"
#include "players/on_foot/foot_predict/foot_predict_lua.h"
#include "core/lua/cpu_home_lua.h"
#include "core/lua/timer_resolution_lua.h"
#include "determinism/scripts/radar/lua/gravidar_round_robin_lua.h"
#include "determinism/navigation/lua/path_determinism_lua.h"
#include "presentation/render/lua/render_rng_lua.h"
#include "determinism/physics/lua/bullet_cadence_lua.h"
#include "presentation/ui/lua/speech_clock_lua.h"
#include "determinism/scripts/npc/lua/speak_timer_lua.h"
#include "presentation/ui/speech_local/speech_local_lua.h"
#include "diagnostics/watches/motion_watch/motion_watch_lua.h"
#include "determinism/flight/lua/solver_init_lua.h"
#include "determinism/physics/lua/island_order_lua.h"
#include "x4/lua/code_protect_lua.h"
#include "x4/lua/unwind_lua.h"
#include "determinism/physics/lua/contact_orient_lua.h"
#include "diagnostics/traces/lua/fit_rows_lua.h"
#include "determinism/physics/lua/constraint_trace_lua.h"
#include "determinism/navigation/lua/tempzone_order_lua.h"
#include "determinism/random/warp_rng/warp_rng_lua.h"
#include "determinism/scripts/lua/hazard_check_lua.h"
#include "players/lua/player_timer_lua.h"
#include "presentation/ui/lua/ship_sound_lua.h"
#include "players/on_foot/lua/foot_figure_lua.h"
#include "determinism/scripts/lua/timed_sweep_lua.h"
#include "presentation/render/lua/head_own_lua.h"
#include "players/camera/lua/fpc_base_lua.h"
#include "presentation/ui/lua/local_audio_lua.h"
#include "presentation/ui/lua/map_specs_lua.h"
#include "presentation/ui/lua/map_fresh_lua.h"
#include "determinism/attention/lua/view_events_lua.h"
#include "presentation/ui/replay/lua/ui_holds_lua.h"
#include "determinism/random/move_rng/move_rng_lua.h"
#include "determinism/scripts/lua/command_order_lua.h"
#include "determinism/navigation/lua/nav_player_lua.h"
#include "determinism/navigation/lua/nav_cadence_lua.h"
#include "presentation/ui/lua/scan_long_lua.h"
#include "presentation/render/lua/parked_lua.h"
#include "session/lua/seta_lua.h"
#include "presentation/ui/replay/ui_replay/ui_replay_scan_lua.h"
#include "presentation/ui/lua/scan_mode_lua.h"
#include "determinism/attention/lua/view_cameras_lua.h"
#include "diagnostics/watches/step_watch/step_watch_lua.h"
#include "diagnostics/census/lua/attention_census_lua.h"
#include "determinism/attention/hybrid/hybrid_lua.h"
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (methods_answer) */
/* gate.check_stride(N), measurement only (native_gate_overhead_off.checks): the checks on every Nth tick.
 * 0 never, 1 (the gate's own) every tick. A lost site or a failure is then seen up to N ticks late. */
static int lua_check_stride(lua_State *L) {
    double n = p_lua_tonumber(L, 1);
    int ok = !used && isfinite(n) && floor(n) == n && n >= 0 && n <= 1000000;
    if (ok) {
        gate_check_stride = (unsigned)n;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.check_turns(N), 1..64 (native_gate_check_turns; 16 without a call): heavy checks every Nth tick. */
static int lua_check_turns(lua_State *L) {
    double n = p_lua_tonumber(L, 1);
    int ok = isfinite(n) && floor(n) == n && n >= 1 && n <= 64 &&
             (!used || n == gate_check_turns); /* the same again after a UI reload */
    if (ok) {
        gate_check_turns = (unsigned)n;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.fast_reads(): native_gate_fast_reads, see read_local. */
static int lua_fast_reads(lua_State *L) {
    (void)L;
    read_local_fast = 1;
    p_lua_pushnumber(L, 1);
    return 1;
}
#endif
#include "diagnostics/lua/status_row_lua.h"
#include "determinism/threads/lua/worker_layout_lua.h"
#include "core/lua/scope_flags_lua.h"
#include "determinism/navigation/lua/path_budget_lua.h"
#include "determinism/attention/view_scenes/view_scenes_lua.h"
#include "determinism/navigation/path_transforms/path_transforms_lua.h"
#include "determinism/physics/body_pose/body_pose_lua.h"
#include "presentation/render/lua/texture_find_lua.h"
#include "determinism/scripts/radar/lua/radar_walk_lua.h"
#include "determinism/physics/lua/physics_calls_lua.h"
#include "determinism/threads/lua/traffic_signal_lua.h"
#include "determinism/attention/view_points/view_points_lua.h"
#include "determinism/threads/lua/area_jobs_lua.h"
#include "presentation/render/lua/anim_listeners_lua.h"
#include "presentation/ui/lua/undock_screen_lua.h"
#include "determinism/physics/lua/zone_pending_lua.h"
#include "diagnostics/watches/lua/anark_watch_lua.h"
#include "players/factions/faction_present/faction_present_lua.h"
#include "players/factions/lua/company_accounts_lua.h"
#include "presentation/render/lua/escort_present_lua.h"
#include "presentation/ui/menus/lua/order_drag_lua.h"
#include "determinism/random/lua/swarm_seed_lua.h"
#include "players/factions/lua/faction_notices_lua.h"
#include "presentation/ui/menus/md_fullscreen/md_fullscreen_lua.h"
#include "presentation/ui/menus/md_media/md_media_lua.h"
#include "presentation/ui/menus/lua/md_presentation_lua.h"
#include "players/missions/lua/mission_waypoint_lua.h"
#include "players/missions/lua/offer_discovery_lua.h"
#include "players/missions/mission_owners/mission_owners_lua.h"
#include "presentation/ui/replay/lua/conversation_owner_lua.h"
#include "determinism/physics/lua/weapon_fire_lua.h"
#include "determinism/scripts/lua/engine_event_lua.h"
#include "determinism/float/lua/portable_math_lua.h"
#include "diagnostics/traces/ik_diag.h" /* gate.ik_joints: IKJOINT rows (native_gate_ik_diag, diagnostic) */
#include "determinism/physics/body_look.h" /* gate.body_look: an object's physics bodies, scene and frame */
#include "determinism/physics/lua/impulse_lua.h"
#include "diagnostics/watches/lua/nav_refresh_watch_lua.h"
#include "determinism/navigation/lua/nav_search_lua.h"
#include "diagnostics/watches/lua/spline_calc_watch_lua.h"
#include "determinism/flight/lua/safe_pos_order_lua.h"
#include "determinism/float/lua/exact_reciprocal_lua.h"
#include "determinism/float/lua/fp_env_lua.h"
#include "determinism/float/lua/decimal_lua.h"
#include "determinism/navigation/lua/highway_players_lua.h"
#include "determinism/flight/lua/dock_store_lua.h"
#include "players/slots/pilot_travel/pilot_travel_lua.h"
#include "determinism/navigation/lua/gate_sweep_lua.h"
#include "determinism/attention/lua/ship_bodies_lua.h"
#include "players/slots/lua/turret_assist_lua.h"
#include "determinism/random/lua/turret_boot_lua.h"
#include "players/slots/lua/pilot_bomb_lua.h"
#include "presentation/render/anim_clock/anim_clock_lua.h"
#include "presentation/ui/lua/hud_weapons_lua.h"
#include "players/slots/cover_slots/cover_slots_lua.h"
#include "diagnostics/census/lua/supply_rows_lua.h"
#include "diagnostics/census/lua/supply_wants_lua.h"
#include "determinism/scripts/lua/loadout_order_lua.h"
/* the status with Windows' own fields (FR26, determinism/float/fp_redirect_win.h) */
#define fr_status fr_status_win
#include "determinism/float/lua/fp_redirect_lua.h"
#undef fr_status
#include "diagnostics/traces/step_trace/step_trace_lua.h"
#include "diagnostics/census/lua/coverage_lua.h"
#include "determinism/creation/lua/macro_arena_lua.h"
#include "determinism/scripts/lua/pick_order_lua.h"
#include "determinism/scripts/lua/order_canon_lua.h"
#include "determinism/creation/lua/world_identity_lua.h"
#include "session/lua/userdata_lua.h"
#include "presentation/ui/replay/lua/ui_exports_lua.h"
#include "presentation/ui/replay/ui_lazy/ui_lazy_lua.h"
#include "determinism/random/lua/build_rng_lua.h"
#include "determinism/random/lua/engine_rng_lua.h"
#include "diagnostics/traces/physics_trace/physics_trace_lua.h"
#include "determinism/physics/shape_order/shape_order_lua.h"
#include "presentation/render/character_play/character_play_lua.h"
#include "determinism/random/lua/present_rng_lua.h"
#include "determinism/navigation/nav_octree/nav_octree_lua.h"
#include "determinism/navigation/nav_mesh/nav_mesh_lua.h"
#include "determinism/attention/lua/quiet_cells_lua.h"
#include "determinism/attention/field_scan/field_scan_lua.h"
#include "determinism/attention/lua/region_camera_kept_lua.h"
#include "determinism/scripts/radar/lua/gravidar_deadlines_lua.h"
#include "determinism/scripts/radar/lua/gravidar_digest_lua.h"
#include "diagnostics/census/sample_profile/sample_profile_lua.h"
#include "determinism/physics/mass_traffic/mass_traffic_lua.h"
#include "diagnostics/census/lua/border_census_lua.h"
#include "determinism/navigation/lua/travel_snapshot_lua.h"
#include "determinism/navigation/path_parallel/path_parallel_lua.h"
#include "determinism/navigation/lua/path_pass_lua.h"
#include "determinism/navigation/lua/path_stamp_lua.h"
#include "determinism/scripts/radar/lua/gravidar_turn_lua.h"
#include "determinism/scripts/radar/gravidar_players/gravidar_players_lua.h"
#include "determinism/navigation/lua/travel_determinism_lua.h"
#include "determinism/random/lua/event_rng_lua.h"
#include "determinism/scripts/lua/event_order_lua.h"
#include "determinism/scripts/md/script_rng/script_rng_lua.h"
#include "determinism/scripts/md/lua/script_rng_md_lua.h"
#include "session/lua/boot_hold_lua.h"
#include "determinism/scripts/md/lua/md_resume_rng_lua.h"
#include "determinism/scripts/lua/find_order_lua.h"
#include "determinism/random/lua/region_rng_lua.h"
#include "determinism/random/lua/spawn_rng_lua.h"
#include "determinism/scripts/lua/ai_wait_rng_lua.h"
#include "session/lua/snapshot_fixture_lua.h"
#include "determinism/creation/lua/registry_fixture_lua.h"
#include "determinism/creation/lua/registry_md_lua.h"
#include "determinism/creation/lua/registry_native_lua.h"
#include "determinism/creation/lua/registry_origin_lua.h"
#include "determinism/creation/lua/registry_origin_identity_lua.h"
#include "determinism/creation/registry_creation/registry_creation_lua.h"
#include "determinism/random/lua/creation_rng_lua.h"
#include "diagnostics/traces/creation_trace/creation_trace_lua.h"
/* s.inputs[slot]: the admitted input of the current tick in slot order, the same on every client. */
#include "core/gate_lua_inputs.h"
#include "core/gate/poll.h"
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (methods_answer) */
/* gate.stop: finish(1); 1 when X4's code came back. */
static int lua_stop(lua_State *L) {
    p_lua_pushnumber(L, x4gate_stop());
    return 1;
}
#endif

/* ---- Reads of X4 memory ---- */

#include "core/gate/reads.h"

/* ---- gate.actor: one sampled ship's state (diagnostic) ---- */

#include "core/gate/actor.h"
#include "determinism/flight/lua/spline_lua.h"
#include "determinism/scripts/lua/ai_lua.h"
#include "determinism/navigation/lua/agent_lua.h"
#include "determinism/physics/lua/weapon_lua.h"
#include "diagnostics/traces/lua/params_trace_lua.h"
#include "determinism/navigation/lua/nav_lua.h"
#include "diagnostics/traces/lua/velocity_lua.h"
#include "determinism/physics/lua/body_lua.h"
#include "determinism/physics/lua/body_mass_lua.h"
#include "determinism/physics/lua/shape_lua.h"
#include "determinism/physics/lua/bullet_lua.h"
#include "determinism/random/lua/death_lua.h"
#include "determinism/physics/lua/mass_lua.h"

/* ---- Lua methods: play mode, unowned sites, the observer's losses ---- */

#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (methods_answer) */
/* gate.play_mode(): native_gate_play_mode, before the boot. */
static int lua_play_mode(lua_State *L) {
    gate_play_mode = 1;
    p_lua_pushnumber(L, 1);
    return 1;
}
/* gate.unowned(): the first gate_sites_owned term that failed at a stop with reason 3, else nil. */
static int lua_unowned(lua_State *L) {
    if (gate_unowned_detail) {
        p_lua_pushlstring(L, gate_unowned_detail, strlen(gate_unowned_detail));
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#endif
#include "determinism/scripts/lua/interrupt_faults_lua.h"
#include "determinism/random/lua/economy_load_lua.h"
#include "diagnostics/census/lua/build_rows_lua.h"
#include "determinism/flight/lua/flight_lua.h"
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (methods_answer) */
/* What the row tables lost, from any module: never a reason to stop, always worth seeing. */
static int lua_observer_status(lua_State *L) {
    char out[384];
    int n = snprintf(
            out, sizeof(out),
            "play_mode=%d interrupt=%llu step=%llu nested=%llu npc=%llu radar=%llu radar_unreadable=%llu bullet=%llu death=%llu shape=%llu contacts_truncated=%llu",
            gate_play_mode, (unsigned long long)interrupt_dropped, (unsigned long long)interrupt_step_dropped,
            (unsigned long long)nested_action_dropped, (unsigned long long)npc_action_dropped,
            (unsigned long long)radar_dropped, (unsigned long long)radar_unreadable,
            (unsigned long long)bullet_dropped, (unsigned long long)death_dropped,
            (unsigned long long)shape_lifetime_dropped, (unsigned long long)gravidar_contacts_truncated);
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#endif
#include "determinism/scripts/lua/interrupt_lua.h"
#include "players/input/pilot_inputs/pilot_inputs_lua.h"
#include "players/slots/pilot_slots/pilot_slots_lua.h"
#include "players/slots/lua/pilot_room_attention_lua.h"
#include "players/slots/pilot_join/pilot_join_lua.h"
#include "players/input/lua/pilot_device_lua.h"
#include "players/input/pilot_native/pilot_native_lua.h"
#include "players/input/pilot_stock/c_kept_lua.h"
#include "players/slots/pilot_present/pilot_present_lua.h"
#include "presentation/ui/lua/ship_open_lua.h"
#include "players/slots/pilot_death/pilot_death_lua.h"
#include "players/on_foot/pilot_foot/pilot_foot_lua.h"
#include "players/on_foot/pilot_foot_body/pilot_foot_body_lua.h"
#include "players/on_foot/pilot_foot_slots/pilot_foot_slots_lua.h"
#include "players/slots/lua/pilot_helm_lua.h"
#include "players/slots/pilot_teleport/pilot_teleport_lua.h"
#include "players/on_foot/lua/pilot_foot_transport_lua.h"
#include "players/slots/lua/pilot_start_lua.h"
#include "players/input/lua/pilot_early_lua.h"
#include "players/input/lua/pilot_fresh_lua.h"
#include "players/input/lua/input_times_lua.h"
#include "determinism/attention/lua/cutscene_ready_lua.h"
#include "diagnostics/lua/crash_note_lua.h"
#include "players/camera/lua/pilot_hud_zone_lua.h" /* gate.pilot_present_hud_zone */
#include "players/slots/lua/pilot_transit_lua.h" /* gate.pilot_present_transit (players/slots/pilot_transit.h) */
#include "presentation/ui/replay/ui_replay/ui_replay_kept_lua.h"
#include "presentation/ui/replay/ui_guard/ui_guard_lua.h"
#include "presentation/ui/menus/ui_build/ui_build_lua.h"
#include "players/missions/ui_missions/ui_missions_lua.h"
#include "presentation/ui/menus/ui_trade/ui_trade_lua.h"
#include "players/factions/ui_faction/ui_faction_lua.h"
#include "players/inventory/lua/ui_inventory_lua.h"
#include "presentation/ui/menus/player_settings/player_settings_lua.h" /* native_gate_player_settings_per_slot */
#include "players/input/pilot_predict/pilot_predict_lua.h"
#include "presentation/ui/own_predict_hud.h"
#include "presentation/render/own_throttle.h" /* the own ship's throttle, boost and travel drive at once */
#include "diagnostics/census/render_stats.h" /* gate.render_stats: X4's render and effect counters */
#include "diagnostics/census/sound_census.h" /* gate.sound_census: X4's playing voices and their gains */
#include "players/player_colours.h" /* every other player in its own colour: HUD brackets, radar, map */
#include "presentation/ui/mode_tint.h" /* a player 2..N's own mode tint on its own screen (gate.mode_tint) */
#include "presentation/ui/lua/mode_tint_lua.h"
#include "presentation/ui/hud_events.h" /* X4's HUD scripts set up again for a player 2..N */
#include "presentation/ui/lua/hud_events_lua.h"
#include "presentation/ui/hud_boxes.h" /* the HUD's boxes moved to every drawn frame's projections */
#include "players/input/pilot_aim.h" /* gun aim per player: each slot's manual aim on its leased guns */
#include "presentation/render/pilot_aim_present.h" /* this client's own guns drawn at its latest aim */
#include "presentation/render/own_predict/own_predict_lua.h"
#include "determinism/flight/own_solver/own_solver_lua.h"
#include "presentation/render/own_throttle/own_throttle_lua.h"
#include "players/slots/virtual_players/virtual_players_lua.h"
#include "determinism/physics/hit_native/hit_native_lua.h"
#include "session/join/lua/join_kept_lua.h" /* hot join (session/join/join.h) */
#include "session/lua/periodic_save_lua.h"
#include "players/factions/lua/research_owner_lua.h"
#include "session/join/lua/join_passes_lua.h"
#include "session/join/lua/join_pctl_lua.h"
#include "determinism/physics/lua/shield_state_lua.h"
#include "session/world_hash/world_hash_lua.h"
#include "determinism/random/lua/ship_lua.h"
#include "determinism/random/lua/actor_all_lua.h"
#include "determinism/navigation/lua/tempzone_local_lua.h"
#include "determinism/creation/lua/guidance_local_lua.h"
#include "presentation/ui/menus/ui_construct/ui_construct_lua.h"
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (methods_answer) */
/* gate.view_slots(): the view cache's 'current' and 'published' slot indexes, as GetWorldTransform chooses
 * them (diagnostic, read-only). */
static int lua_view_slots(lua_State *L) {
    char out[64];
    uint32_t cur = 0, pub = 0;
    int n = 0;
    if (accept_ui() && read_local(X4P(0x38f4ee0u), &cur, 4) && read_local(X4P(0x38f4eb4u), &pub, 4)) {
        n = snprintf(out, sizeof(out), "cur=%u pub=%u", cur, pub);
    }
    if (n > 0) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#endif
#include "determinism/random/lua/death_all_lua.h"
#include "determinism/creation/runtime_ids/runtime_ids_lua.h"
#include "determinism/creation/world_created/world_created_lua.h"
#include "determinism/scripts/lua/interrupt_step_lua.h"
#include "determinism/scripts/npc/lua/nested_action_lua.h"
#include "determinism/scripts/npc/lua/npc_action_lua.h"
#include "determinism/scripts/npc/lua/npc_trigger_lua.h"
#include "determinism/scripts/npc/lua/npc_provenance_lua.h"
#include "determinism/scripts/npc/lua/npc_pilot_lua.h"
#include "determinism/scripts/npc/lua/npc_rng_lua.h"
#include "determinism/scripts/npc/lua/npc_enqueue_lua.h"
#include "determinism/scripts/npc/lua/npc_finish_lua.h"
#include "determinism/scripts/npc/lua/npc_ready_lua.h"
#include "determinism/scripts/npc/lua/npc_deadline_lua.h"
#include "determinism/scripts/npc/lua/npc_speak_lua.h" /* last: the switch's shell checks see all five */
#include "determinism/physics/lua/contact_lua.h"
#include "determinism/physics/lua/contact_properties_lua.h"
#include "determinism/physics/lua/damage_lua.h"
#include "determinism/scripts/radar/gravidar/gravidar_lua.h"
#include "determinism/scripts/radar/lua/radar_lua.h"
#include "determinism/attention/lua/attention_lua.h"
#include "core/net/lua/portable_windows_lua.h"
#include "determinism/float/lua/rotation_win_lua.h"
#include "core/lua/gate_lua.h" /* last: the gate's ported parts (shell checks see every part) */

/* ---- luaopen_x4lan_gate: X4's Lua functions and the method list ---- */

#ifdef X4MP_RUST_GATE
int x4gate_luaopen_x4lan_gate(lua_State *L, LPVOID callbacks, size_t count);
int x4gate_dll_main(uint32_t reason, LPVOID reserved);
#endif

GATE_EXPORT int luaopen_x4lan_gate(lua_State *L) {
#ifndef X4MP_RUST_GATE
    HMODULE runtime = GetModuleHandleW(L"lua51_64.dll");
    if (!runtime) {
        return 0;
    }
    x4_select_running();
#define RESOLVE(name)                                  \
    p_##name = (void *)GetProcAddress(runtime, #name); \
    if (!p_##name)                                     \
    return 0
    RESOLVE(lua_tonumber);
    RESOLVE(lua_tolstring);
    RESOLVE(lua_pushnumber);
    RESOLVE(lua_pushnil);
    RESOLVE(lua_pushlstring);
    RESOLVE(lua_createtable);
    RESOLVE(lua_setfield);
    RESOLVE(lua_pushcclosure);
#undef RESOLVE
    p_lua_rawseti = (void *)GetProcAddress(runtime, "lua_rawseti");
    p_lua_touserdata = (void *)GetProcAddress(runtime, "lua_touserdata");
    p_lua_createtable(L, 0, 4);
#define METHOD(name)                      \
    p_lua_pushcclosure(L, lua_##name, 0); \
    p_lua_setfield(L, -2, #name)
#else
    /* Only this unit sees every static lua_NAME. Rust pairs each callback with its name in list order. */
    lua_CFunction callbacks[1110];
    size_t method_count = 0;
#define METHOD(name)                                                    \
    do {                                                                \
        if (method_count == sizeof(callbacks) / sizeof(callbacks[0])) { \
            return 0;                                                   \
        }                                                               \
        callbacks[method_count++] = lua_##name;                         \
    } while (0)
#endif
    METHOD(sha256);
    METHOD(x4_build);
    METHOD(hud_event);
    METHOD(hud_event_status);
    METHOD(hud_mission);
    METHOD(mpp_claim_up);
    METHOD(border_census);
    METHOD(border_census_status);
    METHOD(border_row);
    METHOD(path_keyed);
    METHOD(start);
    METHOD(report);
    METHOD(poll);
    METHOD(ui_key);
    METHOD(ui_key_map);
    METHOD(ui_foreground);
    METHOD(stop);
    METHOD(actor);
    METHOD(boot);
    METHOD(load_requested);
    METHOD(frame_timing);
    METHOD(memory_status);
    METHOD(qpc_us);
    METHOD(timer_resolution);
    METHOD(timer_resolution_status);
    METHOD(full_speed);
    METHOD(cpu_home);
    METHOD(cpu_home_status);
    METHOD(path_determinism);
    METHOD(path_determinism_status);
    METHOD(path_determinism_restamp);
    METHOD(path_determinism_fast);
    METHOD(path_determinism_early);
    METHOD(travel_determinism);
    METHOD(travel_determinism_status);
    METHOD(path_parallel);
    METHOD(path_parallel_status);
    METHOD(path_stamp_status);
    METHOD(path_pass_status);
    METHOD(gravidar_overlap);
    METHOD(gravidar_overlap_status);
    METHOD(gravidar_players);
    METHOD(gravidar_players_status);
    METHOD(gravidar_scanned);
    METHOD(gravidar_turn);
    METHOD(ai_schedule);
    METHOD(ai_schedule_status);
    METHOD(ai_schedule_fallbacks);
    METHOD(event_order);
    METHOD(event_order_status);
    METHOD(event_rows);
    METHOD(event_order_row);
    METHOD(script_rng);
    METHOD(script_rng_status);
    METHOD(script_rng_row);
    METHOD(md_timed_rng);
    METHOD(md_timed_rng_status);
    METHOD(boot_hold);
    METHOD(boot_hold_status);
    METHOD(md_resume_rng);
    METHOD(md_resume_rng_status);
    METHOD(md_resume_rng_row);
    METHOD(ai_wait_rng);
    METHOD(ai_wait_rng_status);
    METHOD(ai_wait_rng_row);
    METHOD(gravidar_key);
    METHOD(gravidar_time);
    METHOD(gravidar_key_status);
    METHOD(gravidar_watch);
    METHOD(gravidar_watch_row);
    METHOD(gravidar_watch_set);
    METHOD(gravidar_watch_status);
    METHOD(gravidar_posts);
    METHOD(gravidar_posts_probe);
    METHOD(gravidar_posts_status);
    METHOD(gravidar_post_row);
    METHOD(gravidar_wide);
    METHOD(gravidar_wide_status);
    METHOD(flight);
    METHOD(avoidance);
    METHOD(ai);
    METHOD(agent);
    METHOD(ship);
    METHOD(travel_snapshot);
    METHOD(travel_snapshot_status);
    METHOD(event_rng);
    METHOD(event_rng_status);
    METHOD(event_rng_row);
    METHOD(render_rng_split);
    METHOD(render_rng_split_status);
    METHOD(bullet_cadence);
    METHOD(bullet_cadence_status);
    METHOD(speak_timer);
    METHOD(speak_timer_status);
    METHOD(speech_local);
    METHOD(speech_conv_note);
    METHOD(speech_local_frame);
    METHOD(speech_local_status);
    METHOD(speech_local_rows);
    METHOD(speech_clock);
    METHOD(speech_clock_status);
    METHOD(world_hash_shields);
    METHOD(world_hash_shields_status);
    METHOD(nav_cadence);
    METHOD(nav_cadence_status);
    METHOD(nav_cadence_row);
    METHOD(nav_cadence_watch);
    METHOD(nav_probe_init);
    METHOD(nav_params_init);
    METHOD(nav_player);
    METHOD(nav_player_status);
    METHOD(command_order);
    METHOD(command_order_status);
    METHOD(command_order_row);
    METHOD(attention_all);
    METHOD(attention_all_status);
    METHOD(command_order_rows);
    METHOD(ship_sound_rng);
    METHOD(ship_sound_rng_status);
    METHOD(player_timer);
    METHOD(player_timer_status);
    METHOD(hazard_check);
    METHOD(hazard_check_status);
    METHOD(warp_rng);
    METHOD(warp_rng_status);
    METHOD(warp_rng_row);
    METHOD(island_order);
    METHOD(island_order_status);
    METHOD(solver_init);
    METHOD(solver_init_status);
    METHOD(solver_init_row);
    METHOD(solver_init_site);
    METHOD(contact_orient);
    METHOD(contact_orient_status);
    METHOD(constraint_diag);
    METHOD(constraint);
    METHOD(constraint_clear);
    METHOD(constraint_status);
    METHOD(fit_rows);
    METHOD(fit_row);
    METHOD(fit_status);
    METHOD(tempzone_order);
    METHOD(tempzone_live);
    METHOD(tempzone_record);
    METHOD(tempzone_order_status);
    METHOD(tempzone_order_row);
    METHOD(unwind_status);
    METHOD(code_protect_status);
    METHOD(unwind_row);
    METHOD(unwind_compare);
    METHOD(unwind_fast);
    METHOD(scope_flags);
    METHOD(scope_flags_status);
    METHOD(gravidar_wide_plans);
    METHOD(unwind_audit);
    METHOD(unwind_audit_row);
    METHOD(view_points);
    METHOD(view_present);
    METHOD(view_points_frame);
    METHOD(view_points_status);
    METHOD(view_points_rows);
    METHOD(view_points_row);
    METHOD(view_points_triggers);
    METHOD(view_cameras);
    METHOD(view_cameras_animated);
    METHOD(view_cameras_status);
    METHOD(scan_long);
    METHOD(scan_long_status);
    METHOD(scan_long_look);
    METHOD(scan_mode);
    METHOD(scan_mode_status);
    METHOD(seta);
    METHOD(seta_status);
    METHOD(seta_state);
    METHOD(scan_start);
    METHOD(scan_diag);
    METHOD(scan_trace);
    METHOD(view_points_ui);
    METHOD(view_points_source);
    METHOD(region_camera);
    METHOD(region_camera_frame);
    METHOD(region_camera_uncovered);
    METHOD(region_camera_standins);
    METHOD(view_points_max);
    METHOD(pilot_slots_registry);
    METHOD(missions_per_player);
    METHOD(mpp_claim);
    METHOD(mpp_scope);
    METHOD(mpp_unscope);
    METHOD(mpp_status);
    METHOD(mpp_sched);
    METHOD(mpp_owner);
    METHOD(mpp_generate);
    METHOD(mpp_story);
    METHOD(mpp_first);
    METHOD(md_presentation);
    METHOD(md_presentation_help);
    METHOD(md_presentation_status);
    METHOD(md_media);
    METHOD(area_jobs);
    METHOD(area_jobs_status);
    METHOD(area_jobs_defer);
    METHOD(area_jobs_slow);
    METHOD(area_jobs_row);
    METHOD(shared_listeners);
    METHOD(autopilot_handover);
    METHOD(shared_chains);
    METHOD(shared_kinds);
    METHOD(faction_notices);
    METHOD(md_media_frame);
    METHOD(md_media_status);
    METHOD(md_media_answer);
    METHOD(md_media_question);
    METHOD(md_menu_state);
    METHOD(md_menu_state_status);
    METHOD(mpp_state);
    METHOD(mpp_restore);
    METHOD(mpp_active_set);
    METHOD(mpp_active_repair);
    METHOD(mpp_active_of);
    METHOD(conversation_owner);
    METHOD(conversation_ends);
    METHOD(conversation_owner_frame);
    METHOD(conversation_owner_take);
    METHOD(conversation_owner_may);
    METHOD(conversation_owner_status);
    METHOD(conversation_owner_state);
    METHOD(conversation_owner_restore);
    METHOD(mpp_ai_frames);
    METHOD(mpp_notices);
    METHOD(shared_groups);
    METHOD(mpp_waypoint);
    METHOD(mpp_discovery);
    METHOD(mpp_notice_rows);
    METHOD(region_camera_status);
    METHOD(field_scan_status);
    METHOD(quiet_cells_status);
    METHOD(region_camera_effect_row);
    METHOD(region_camera_policy_rows);
    METHOD(region_camera_policy_row);
    METHOD(region_camera_highway_rows);
    METHOD(region_camera_highway_row);
    METHOD(weapon_fire_rng);
    METHOD(weapon_fire_rng_status);
    METHOD(motion_watch);
    METHOD(motion_watch_zone);
    METHOD(motion_watch_zone_xs);
    METHOD(motion_watch_digest);
    METHOD(motion_watch_doors);
    METHOD(motion_watch_door_row);
    METHOD(motion_watch_splines);
    METHOD(motion_watch_spline_every);
    METHOD(motion_watch_spline_row);
    METHOD(spline_join_all);
    METHOD(motion_watch_frame);
    METHOD(motion_watch_row);
    METHOD(motion_watch_status);
    METHOD(motion_watch_orders);
    METHOD(motion_watch_order_row);
    METHOD(motion_watch_target_row);
    METHOD(motion_watch_event_row);
    METHOD(motion_watch_refresh_row);
    METHOD(engine_refresh_rng);
    METHOD(engine_refresh_rng_status);
    METHOD(build_rng);
    METHOD(highway_players);
    METHOD(highway_players_status);
    METHOD(pilot_travel);
    METHOD(pilot_travel_status);
    METHOD(ship_bodies);
    METHOD(ship_bodies_status);
    METHOD(gate_sweep);
    METHOD(gate_sweep_status);
    METHOD(turret_assist);
    METHOD(turret_assist_status);
    METHOD(turret_boot);
    METHOD(turret_boot_status);
    METHOD(dock_store);
    METHOD(dock_store_status);
    METHOD(build_rng_status);
    METHOD(supply_rows);
    METHOD(supply_rows_status);
    METHOD(supply_row);
    METHOD(ui_lazy);
    METHOD(ui_lazy_status);
    METHOD(ui_lazy_row);
    METHOD(portable_math);
    METHOD(portable_math_status);
    METHOD(safe_pos_order);
    METHOD(safe_pos_order_status);
    METHOD(safe_pos_dump);
    METHOD(nav_refresh_watch);
    METHOD(nav_refresh_watch_owner);
    METHOD(nav_refresh_watch_window);
    METHOD(nav_local_hold);
    METHOD(nav_local_hold_status);
    METHOD(nav_local_hold_rows);
    METHOD(nav_stores);
    METHOD(nav_stores_status);
    METHOD(nav_stores_rows);
    METHOD(impulse_diag);
    METHOD(impulse_status);
    METHOD(impulse);
    METHOD(ik_joints);
    METHOD(object_words);
    METHOD(body_look);
    METHOD(weapon_check);
    METHOD(nav_refresh_watch_status);
    METHOD(spline_calc_watch);
    METHOD(spline_calc_watch_status);
    METHOD(spline_phase);
    METHOD(route_queue_watch);
    METHOD(nav_search);
    METHOD(nav_search_watch);
    METHOD(nav_search_status);
    METHOD(spline_calc_delay);
    METHOD(exact_reciprocal);
    METHOD(exact_reciprocal_status);
    METHOD(fp_env);
    METHOD(fp_env_status);
    METHOD(decimal);
    METHOD(decimal_status);
    METHOD(supply_wants);
    METHOD(supply_wants_status);
    METHOD(supply_wants_row);
    METHOD(macro_arena);
    METHOD(macro_arena_status);
    METHOD(macro_arena_row);
    METHOD(pick_order);
    METHOD(pick_order_status);
    METHOD(pick_order_row);
    METHOD(order_canon);
    METHOD(order_canon_status);
    METHOD(order_canon_row);
    METHOD(address_order);
    METHOD(address_order_status);
    METHOD(address_order_row);
    METHOD(loadout_order);
    METHOD(loadout_order_status);
    METHOD(loadout_order_row);
    METHOD(step_trace);
    METHOD(step_trace_arm);
    METHOD(step_trace_status);
    METHOD(step_trace_row);
    METHOD(step_chain);
    METHOD(fp_redirect);
    METHOD(fp_redirect_watch);
    METHOD(fp_redirect_status);
    METHOD(fp_redirect_row);
    METHOD(coverage);
    METHOD(coverage_frame);
    METHOD(coverage_status);
    METHOD(coverage_row);
    METHOD(runtime_ids);
    METHOD(runtime_ids_local);
    METHOD(runtime_ids_probe);
    METHOD(runtime_ids_status);
    METHOD(runtime_ids_word);
    METHOD(runtime_ids_map_row);
    METHOD(runtime_ids_caller_row);
    METHOD(runtime_ids_rows);
    METHOD(runtime_ids_row);
    METHOD(runtime_ids_removes);
    METHOD(runtime_ids_remove_row);
    METHOD(death_all);
    METHOD(death_all_status);
    METHOD(death_all_row);
    METHOD(wreck_clock);
    METHOD(wreck_clock_row);
    METHOD(view_slots);
    METHOD(guidance_local);
    METHOD(tempzone_local);
    METHOD(tempzone_local_status);
    METHOD(tempzone_local_course);
    METHOD(guidance_local_status);
    METHOD(view_points_mask);
    METHOD(view_phantoms);
    METHOD(view_phantom_route);
    METHOD(hybrid);
    METHOD(hybrid_frame);
    METHOD(hybrid_proposal);
    METHOD(hybrid_apply);
    METHOD(hybrid_census);
    METHOD(hybrid_private);
    METHOD(hybrid_inside);
    METHOD(hybrid_status);
    METHOD(hybrid_back);
    METHOD(sample_profile);
    METHOD(sample_profile_status);
    METHOD(sample_profile_row);
    METHOD(sample_profile_thread);
    METHOD(attention_census);
    METHOD(attention_census_run);
    METHOD(attention_census_row);
    METHOD(sample_spike_ms);
    METHOD(sample_spike);
    METHOD(path_join_row);
    METHOD(fp_redirect_solver);
    METHOD(fp_redirect_drones);
    METHOD(fp_attack);
    METHOD(fp_attack_watch);
    METHOD(fp_attack_status);
    METHOD(fp_attack_row);
    METHOD(runtime_ids_ui_elements);
    METHOD(runtime_ids_ui_elements_status);
    METHOD(nav_probes);
    METHOD(swarm_seed);
    METHOD(swarm_seed_status);
    METHOD(zone_pending);
    METHOD(zone_pending_status);
    METHOD(anark_watch);
    METHOD(anark_watch_status);
    METHOD(anim_listeners);
    METHOD(anim_listeners_status);
    METHOD(anim_listeners_row);
    METHOD(anim_watch);
    METHOD(anim_watch_row);
    METHOD(undock_screen);
    METHOD(undock_screen_status);
    METHOD(company_accounts);
    METHOD(company_accounts_status);
    METHOD(faction_present);
    METHOD(faction_discover);
    METHOD(faction_present_status);
    METHOD(faction_present_open);
    METHOD(escort_present);
    METHOD(escort_present_set);
    METHOD(order_drag_arm);
    METHOD(order_drag);
    METHOD(escort_present_status);
    METHOD(player_colours);
    METHOD(player_colours_set);
    METHOD(player_colours_status);
    METHOD(render_stats);
    METHOD(sound_census);
    METHOD(hud_boxes);
    METHOD(hud_boxes_status);
    METHOD(md_fullscreen);
    METHOD(md_fullscreen_owner);
    METHOD(md_fullscreen_status);
    METHOD(cover_slots);
    METHOD(cover_slots_status);
    METHOD(cover_slots_look);
    METHOD(hud_weapons);
    METHOD(pilot_bomb);
    METHOD(pilot_bomb_script);
    METHOD(pilot_bomb_status);
    METHOD(hud_weapons_status);
    METHOD(anim_clock);
    METHOD(anim_clock_present);
    METHOD(anim_clock_rest);
    METHOD(anim_clock_status);
    METHOD(anim_clock_hold_row);
    METHOD(anim_clock_def_row);
    METHOD(mode_tint);
    METHOD(mode_tint_look);
    METHOD(engine_event);
    METHOD(physics_trace);
    METHOD(physics_trace_status);
    METHOD(physics_trace_row);
    METHOD(physics_trace_children);
    METHOD(physics_trace_saved);
    METHOD(physics_trace_from);
    METHOD(shape_order);
    METHOD(shape_order_status);
    METHOD(shape_order_row);
    METHOD(shape_keep);
    METHOD(character_play);
    METHOD(character_play_status);
    METHOD(character_play_row);
    METHOD(character_keep);
    METHOD(character_near);
    METHOD(character_near_activation);
    METHOD(character_play_noload);
    METHOD(character_view_loads);
    METHOD(present_rng);
    METHOD(present_rng_status);
    METHOD(present_rng_row);
    METHOD(present_rng_trace);
    METHOD(nav_octree);
    METHOD(nav_octree_status);
    METHOD(nav_octree_row);
    METHOD(nav_octree_report);
    METHOD(nav_octree_agree);
    METHOD(nav_octree_lookup_row);
    METHOD(nav_mesh);
    METHOD(nav_mesh_window);
    METHOD(nav_mesh_report);
    METHOD(nav_mesh_agree);
    METHOD(nav_mesh_slow);
    METHOD(nav_mesh_status);
    METHOD(nav_mesh_frame);
    METHOD(nav_mesh_row);
    METHOD(nav_mesh_watch);
    METHOD(nav_mesh_req_row);
    METHOD(nav_mesh_geom_row);
    METHOD(ui_holds);
    METHOD(ui_holds_status);
    METHOD(view_events);
    METHOD(view_events_status);
    METHOD(map_specs);
    METHOD(map_specs_status);
    METHOD(map_fresh_wants);
    METHOD(map_fresh_add);
    METHOD(map_fresh_row);
    METHOD(map_fresh_status);
    METHOD(local_audio);
    METHOD(local_audio_status);
    METHOD(fpc_base);
    METHOD(fpc_base_status);
    METHOD(head_own);
    METHOD(head_own_status);
    METHOD(timed_sweep);
    METHOD(timed_sweep_status);
    METHOD(timed_sweep_row);
    METHOD(foot_figure_own);
    METHOD(foot_figure_status);
    METHOD(move_rng);
    METHOD(move_rng_status);
    METHOD(move_rng_rows);
    METHOD(move_rng_row);
    METHOD(body_clock);
    METHOD(body_clock_observe);
    METHOD(body_clock_rows);
    METHOD(body_clock_row);
    METHOD(mass_traffic);
    METHOD(mass_traffic_status);
    METHOD(region_pass);
    METHOD(region_pass_status);
    METHOD(region_pass_start);
    METHOD(texture_find);
    METHOD(texture_find_status);
    METHOD(radar_walk);
    METHOD(radar_walk_status);
    METHOD(physics_calls);
    METHOD(physics_calls_status);
    METHOD(traffic_signal);
    METHOD(traffic_signal_status);
    METHOD(gravidar_digest);
    METHOD(gravidar_digest_frame);
    METHOD(gravidar_digest_row);
    METHOD(gravidar_deadlines);
    METHOD(gravidar_deadlines_status);
    METHOD(status_rows_status);
    METHOD(economy_load_rng);
    METHOD(economy_load_rng_status);
    METHOD(build_rows);
    METHOD(build_rows_status);
    METHOD(build_rows_row);
    METHOD(flight_faults);
    METHOD(flight_fault_row);
    METHOD(play_mode);
    METHOD(unowned);
    METHOD(ui_exports);
    METHOD(ui_lazy_callers);
    METHOD(ui_exports_status);
    METHOD(userdata_view);
    METHOD(userdata_status);
    METHOD(userdata_state);
    METHOD(userdata_restore);
    METHOD(ui_exports_row);
    METHOD(ui_exports_relay);
    METHOD(ui_exports_block);
    METHOD(ui_exports_relay_kinds);
    METHOD(ui_exports_take);
    METHOD(ui_exports_name);
    METHOD(runtime_of);
    METHOD(key_of);
    METHOD(ui_exports_address);
    METHOD(observer_status);
    METHOD(npc_action_rows);
    METHOD(interrupt_faults);
    METHOD(interrupt_fault_row);
    METHOD(wire);
    METHOD(propose);
    METHOD(relay_host);
    METHOD(lookahead);
    METHOD(lookahead_status);
    METHOD(sync_view);
    METHOD(tick_rate);
    METHOD(tick_dynamic);
    METHOD(tick_test_load);
    METHOD(tick_dynamic_status);
    METHOD(tick_now);
    METHOD(fast_reads);
    METHOD(check_stride);
    METHOD(check_turns);
    METHOD(parked);
    METHOD(parked_status);
    METHOD(path_budget);
    METHOD(worker_layout);
    METHOD(worker_layout_status);
    METHOD(path_budget_status);
    METHOD(path_transforms);
    METHOD(path_transforms_status);
    METHOD(path_transforms_row);
    METHOD(path_transforms_dock_rows);
    METHOD(path_transforms_rows_all);
    METHOD(view_scenes_anchor);
    METHOD(body_pose);
    METHOD(body_pose_status);
    METHOD(body_pose_row);
    METHOD(pass_stride);
    METHOD(render_frames);
    METHOD(render_frames_status);
    METHOD(render_split);
    METHOD(lookahead_adaptive);
    METHOD(adaptive_forward);
    METHOD(adaptive_status);
    METHOD(adaptive_plan);
    METHOD(wire_crypto);
    METHOD(wire_crypto_status);
    METHOD(render_camera);
    METHOD(render_motion);
    METHOD(render_display_rows);
    METHOD(render_display_status);
    METHOD(render_display_row);
    METHOD(peer_links);
    METHOD(peer_status);
    METHOD(find_order);
    METHOD(find_order_status);
    METHOD(find_order_row);
    METHOD(region_rng);
    METHOD(region_rng_status);
    METHOD(region_rng_row);
    METHOD(spawn_rng);
    METHOD(spawn_rng_status);
    METHOD(spawn_rng_row);
    METHOD(register_weapon);
    METHOD(weapon);
    METHOD(params);
    METHOD(spline);
    METHOD(nav);
    METHOD(radar);
    METHOD(radar_clear);
    METHOD(gravidar);
    METHOD(gravidar_contacts);
    METHOD(damage);
    METHOD(damage_clear);
    METHOD(contact);
    METHOD(contact_clear);
    METHOD(contact_order);
    METHOD(contact_properties);
    METHOD(register_dock_collider);
    METHOD(interrupt);
    METHOD(interrupt_clear);
    METHOD(interrupt_step);
    METHOD(interrupt_step_clear);
    METHOD(nested_action);
    METHOD(nested_action_clear);
    METHOD(npc_action);
    METHOD(npc_action_clear);
    METHOD(npc_exec);
    METHOD(npc_exec_clear);
    METHOD(npc_cause);
    METHOD(npc_trigger);
    METHOD(npc_trigger_clear);
    METHOD(npc_provenance);
    METHOD(npc_pilot_watch);
    METHOD(npc_pilot);
    METHOD(npc_pilot_clear);
    METHOD(npc_speak);
    METHOD(npc_speak_clear);
    METHOD(npc_enqueue);
    METHOD(npc_enqueue_clear);
    METHOD(npc_finish);
    METHOD(npc_finish_clear);
    METHOD(npc_ready);
    METHOD(npc_ready_clear);
    METHOD(npc_deadline);
    METHOD(npc_deadline_clear);
    METHOD(speech_time);
    METHOD(speech_time_status);
    METHOD(speech_time_row);
    METHOD(saved_identity);
    METHOD(created_identities);
    METHOD(created_load);
    METHOD(created_identities_status);
    METHOD(created_row);
    METHOD(created_identity);
    METHOD(created_runtime);
    METHOD(portable_created);
    METHOD(actor_rng_all);
    METHOD(actor_rng_all_status);
    METHOD(actor_rng_ml);
    METHOD(actor_rng_ml_status);
    METHOD(actor_rng_rows);
    METHOD(actor_rng_row);
    METHOD(snapshot_fixture);
    METHOD(snapshot_actor);
    METHOD(snapshot_enroll);
    METHOD(world_capture);
    METHOD(world_capture_nav_v2);
    METHOD(world_capture_spread);
    METHOD(world_spread_status);
    METHOD(world_record);
    METHOD(world_record_write);
    METHOD(world_record_status);
    METHOD(world_nav_hash);
    METHOD(world_nav_status);
    METHOD(world_page);
    METHOD(world_static);
    METHOD(world_watch);
    METHOD(world_detail);
    METHOD(world_health);
    METHOD(world_controller);
    METHOD(world_banks);
    METHOD(portable_config);
    METHOD(portable_ready);
    METHOD(portable_status);
    METHOD(portable_frame);
    METHOD(portable_rotation_config);
    METHOD(portable_rotation_ready);
    METHOD(portable_rotation_status);
    METHOD(portable_rotation_rejection_enable);
    METHOD(portable_rotation_rejection);
    METHOD(portable_transport);
    METHOD(portable_cancel);
    METHOD(pilot_inputs);
    METHOD(pilot_inputs_status);
    METHOD(pilot_why);
    METHOD(pilot_absent);
    METHOD(pilot_handover);
    METHOD(pilot_seat_live_pose);
    METHOD(pilot_present_walk_hud);
    METHOD(pilot_present_walk_camera);
    METHOD(pilot_present_hud_zone);
    METHOD(pilot_present_transit);
    METHOD(pilot_present_sound);
    METHOD(sound_source);
    METHOD(sound_play_scope);
    METHOD(ship_sound_context);
    METHOD(ship_sound_open);
    METHOD(computer_forward);
    METHOD(player_sound_status);
    METHOD(pilot_slots_post);
    METHOD(pilot_slots_room_attention);
    METHOD(pilot_first_stores);
    METHOD(pilot_abort);
    METHOD(pilot_absent_state);
    METHOD(pilot_slots_max);
    METHOD(pilot_absent_restore);
    METHOD(pilot_join_park_at);
    METHOD(pilot_players_state);
    METHOD(pilot_join_state);
    METHOD(pilot_join_in_window);
    METHOD(pilot_join_slotk_quats);
    METHOD(pilot_join_slotk_words);
    METHOD(pilot_dump);
    METHOD(join_passes_admit);
    METHOD(join_passes_status);
    METHOD(join_pctl);
    METHOD(join_pctl_state);
    METHOD(join_pctl_status);
    METHOD(pilot_join_status);
    METHOD(pilot_inputs_frame);
    METHOD(pilot_capture);
    METHOD(pilot_apply);
    METHOD(pilot_pending);
    METHOD(pilot_present_seat_camera);
    METHOD(pilot_device);
    METHOD(pilot_ship);
    METHOD(pilot_native_capture);
    METHOD(pilot_foot_walking);
    METHOD(pilot_slot_post);
    METHOD(pilot_slot_start_post);
    METHOD(pilot_slot_start_foot);
    METHOD(pilot_slot_start_suit);
    METHOD(pilot_slot_aboard);
    METHOD(pilot_foot_floor);
    METHOD(pilot_foot_place);
    METHOD(pilot_native);
    METHOD(pilot_native_refusals);
    METHOD(pilot_stock);
    METHOD(pilot_stock_pins);
    METHOD(pilot_settings_held);
    METHOD(pilot_settings_poke);
    METHOD(pilot_stock_callers);
    METHOD(pilot_present);
    METHOD(pilot_present_pause);
    METHOD(pilot_present_resume);
    METHOD(pilot_present_diff);
    METHOD(pilot_death);
    METHOD(pilot_foot);
    METHOD(pilot_foot_bodies);
    METHOD(pilot_foot_slots);
    METHOD(pilot_chair);
    METHOD(pilot_helm);
    METHOD(pilot_foot_settle);
    METHOD(pilot_foot_seed);
    METHOD(pilot_teleport);
    METHOD(pilot_teleport_frame);
    METHOD(pilot_death_frame);
    METHOD(pilot_death_cause);
    METHOD(pilot_death_ship);
    METHOD(pilot_death_suit);
    METHOD(pilot_death_home);
    METHOD(pilot_death_range);
    METHOD(pilot_death_out);
    METHOD(pilot_suit_wares);
    METHOD(crash_note);
    METHOD(first_wait);
    METHOD(step_watch);
    METHOD(step_watch_status);
    METHOD(arm_early);
    METHOD(cutscene_ready);
    METHOD(cutscene_ready_status);
    METHOD(cutscene_ready_row);
    METHOD(pilot_death_status);
    METHOD(pilot_stock_capture);
    METHOD(pilot_stock_apply);
    METHOD(pilot_stock_inject);
    METHOD(pilot_stock_local);
    METHOD(pilot_magnet);
    METHOD(pilot_input_bank);
    METHOD(pilot_stock_frame);
    METHOD(virtual_players);
    METHOD(virtual_players_status);
    METHOD(virtual_players_regions);
    METHOD(virtual_players_undeclared);
    METHOD(virtual_players_map);
    METHOD(virtual_players_hashes);
    METHOD(virtual_players_raw);
    METHOD(virtual_players_neighbours);
    METHOD(ui_replay);
    METHOD(ui_replay_pins);
    METHOD(ui_replay_take);
    METHOD(ui_replay_stage);
    METHOD(ui_replay_push);
    METHOD(ui_replay_ref);
    METHOD(ui_replay_resolve);
    METHOD(ui_replay_lua);
    METHOD(ui_replay_bypass);
    METHOD(ui_replay_result);
    METHOD(ui_replay_frame);
    METHOD(ui_replay_status);
    METHOD(ui_replay_refusals);
    METHOD(ui_replay_fail);
    METHOD(ui_replay_saved);
    METHOD(ui_replay_missile_hold);
    METHOD(ui_replay_queue_run);
    METHOD(ui_replay_queue_seen);
    METHOD(ui_replay_queue_index);
    METHOD(ui_replay_ship_refused);
    METHOD(ui_replay_local);
    METHOD(ui_guard);
    METHOD(ui_compslot);
    METHOD(ui_compslot_talk);
    METHOD(ui_reload_hold);
    METHOD(ui_guard_pins);
    METHOD(ui_guard_status);
    METHOD(ui_guard_refusals);
    METHOD(ui_build);
    METHOD(ui_build_add);
    METHOD(ui_build_flush);
    METHOD(ui_build_part);
    METHOD(ui_build_step);
    METHOD(ui_build_lua_done);
    METHOD(ui_build_frame);
    METHOD(ui_build_status);
    METHOD(ui_build_refusals);
    METHOD(ui_build_plan);
    METHOD(ui_build_planned);
    METHOD(ui_missions);
    METHOD(ui_missions_push);
    METHOD(ui_missions_run);
    METHOD(ui_missions_cue_ref);
    METHOD(ui_missions_cue_resolve);
    METHOD(ui_missions_frame);
    METHOD(ui_missions_state);
    METHOD(ui_missions_status);
    METHOD(ui_missions_rows);
    METHOD(ui_trade_pins);
    METHOD(ui_trade_run);
    METHOD(ui_trade_subject);
    METHOD(ui_trade_scope);
    METHOD(ui_trade_scope_end);
    METHOD(ui_trade_money);
    METHOD(ui_trade_account);
    METHOD(ui_trade_frame);
    METHOD(ui_trade_status);
    METHOD(ui_inventory);
    METHOD(ui_inventory_scope);
    METHOD(ui_inventory_player);
    METHOD(ui_inventory_status);
    METHOD(ui_inventory_kinds);
    METHOD(ui_faction_pins);
    METHOD(ui_faction);
    METHOD(ui_faction_part);
    METHOD(ui_faction_run);
    METHOD(ui_faction_frame);
    METHOD(ui_faction_state);
    METHOD(ui_faction_status);
    METHOD(ui_faction_refusals);
    METHOD(ui_faction_view);
    METHOD(player_settings_pins);
    METHOD(player_settings);
    METHOD(player_settings_faction);
    METHOD(player_settings_state);
    METHOD(player_settings_status);
    METHOD(player_settings_themes);
    METHOD(pilot_predict);
    METHOD(pilot_predict_frame);
    METHOD(pilot_predict_status);
    METHOD(pilot_predict_raw);
    METHOD(map_watch);
    METHOD(map_watch_arm);
    METHOD(fx_clock_arm);
    METHOD(fx_clock_status);
    METHOD(display_clock);
    METHOD(display_clock_status);
    METHOD(render_radar);
    METHOD(render_radar_status);
    METHOD(render_shots);
    METHOD(render_ahead);
    METHOD(render_shots_bend);
    METHOD(render_shots_status);
    METHOD(render_clock);
    METHOD(render_pacing);
    METHOD(render_smooth);
    METHOD(render_smooth_status);
    METHOD(crowd_watch);
    METHOD(crowd_watch_status);
    METHOD(render_wide);
    METHOD(render_wide_status);
    METHOD(render_midstep);
    METHOD(render_pace_status);
    METHOD(ui_frames);
    METHOD(ui_frames_status);
    METHOD(ui_frames_extra);
    METHOD(render_midstep_status);
    METHOD(render_present_status);
    METHOD(render_foot);
    METHOD(render_foot_rows);
    METHOD(render_foot_figure);
    METHOD(render_foot_status);
    METHOD(render_foot_row);
    METHOD(foot_predict);
    METHOD(foot_predict_rows);
    METHOD(foot_predict_status);
    METHOD(foot_predict_row);
    METHOD(own_predict);
    METHOD(own_predict_feel);
    METHOD(own_predict_hud);
    METHOD(own_predict_hud_arm);
    METHOD(own_predict_hud_open);
    METHOD(own_predict_hud_status);
    METHOD(own_predict_frame);
    METHOD(own_predict_status);
    METHOD(pilot_early);
    METHOD(pilot_early_status);
    METHOD(pilot_fresh);
    METHOD(input_times_status);
    METHOD(own_solver);
    METHOD(own_solver_frame);
    METHOD(own_solver_delta);
    METHOD(own_solver_dump);
    METHOD(own_solver_status);
    METHOD(own_solver_draw);
    METHOD(own_solver_near);
    METHOD(pilot_stock_cursor);
    METHOD(own_throttle_arm);
    METHOD(own_throttle_frame);
    METHOD(own_throttle_speed);
    METHOD(own_throttle_status);
    METHOD(hit_claims);
    METHOD(hit_claims_admit);
    METHOD(hit_claims_resolve);
    METHOD(hit_claims_proposal);
    METHOD(hit_claims_status);
    METHOD(input_mux);
    METHOD(input_split);
    METHOD(pilot_fire);
    METHOD(pilot_fire_stock);
    METHOD(pilot_aim);
    METHOD(pilot_aim_script);
    METHOD(pilot_aim_status);
    METHOD(pilot_aim_present);
    METHOD(pilot_aim_present_status);
    METHOD(pilot_fire_frame);
    METHOD(pilot_fire_guns);
    METHOD(pilot_fire_status);
    METHOD(ship_reserve);
    METHOD(ship_bind);
    METHOD(ship_status);
    METHOD(ship_raw_motion);
    METHOD(registry_md);
    METHOD(registry_update);
    METHOD(registry_origin);
    METHOD(registry_origin_identity);
    METHOD(creation_trace_config);
    METHOD(creation_trace_status);
    METHOD(creation_trace_row);
    METHOD(creation_rng_config);
    METHOD(creation_rng_status);
    METHOD(creation_rng_row);
    METHOD(creation_rng_ack_status);
    METHOD(registry_creation_config);
    METHOD(registry_creation_status);
    METHOD(registry_creation_identity);
    METHOD(registry_creation_operation);
    METHOD(velocity);
    METHOD(body);
    METHOD(body1_mass_census);
    METHOD(shape);
    METHOD(bullet);
    METHOD(bullet_clear);
    METHOD(death);
    METHOD(death_clear);
    METHOD(mass);
    METHOD(mass_clear);
    METHOD(attention);
    METHOD(shape_lifetime);
    METHOD(shape_lifetime_clear);
    METHOD(save_arm);
    METHOD(save_result);
    METHOD(save_file);
    METHOD(research_per_faction);
    METHOD(research_status);
    METHOD(research_receipt);
    METHOD(research_list);
    METHOD(join_t1_row);
    METHOD(join_arm);
    METHOD(join_result);
    METHOD(join_load);
    METHOD(join_handover);
    METHOD(join_base);
    METHOD(join_lua);
    METHOD(traffic_active_state);
    METHOD(traffic_active_restore);
    METHOD(traffic_pass_status);
    METHOD(traffic_quiet_at);
    METHOD(join_lua_state);
    METHOD(join_status);
    METHOD(join_watch);
    METHOD(join_watch_span);
    METHOD(join_refwatch);
    METHOD(join_refwatch_from);
    METHOD(join_refwatch_peek);
    METHOD(join_refwatch_at);
    METHOD(join_shape_at);
    METHOD(join_hold_boot_events);
    METHOD(join_precise);
    METHOD(join_ids);
    METHOD(join_view_skip);
    METHOD(join_viewf_write);
    METHOD(join_viewf_bits);
    METHOD(join_pend);
    METHOD(join_viewl);
    METHOD(join_rcnt);
    METHOD(join_ecos);
    METHOD(join_shpw);
    METHOD(join_shpw_words);
    METHOD(join_trdn);
    METHOD(join_npca);
    METHOD(join_jobg);
    METHOD(join_jobw);
    METHOD(join_code);
    METHOD(join_engr);
    METHOD(join_shgr);
    METHOD(join_resv);
    METHOD(join_zref);
    METHOD(join_capture_threads);
    METHOD(join_save_level);
    METHOD(join_sref);
    METHOD(join_pmod);
    METHOD(join_need);
    METHOD(join_acct);
    METHOD(join_kids);
    METHOD(join_door);
    METHOD(join_dron);
    METHOD(join_refp);
    METHOD(join_spwn);
    METHOD(join_defr);
    METHOD(join_bclk);
    METHOD(join_hwcf);
    METHOD(join_pcsv);
    METHOD(join_conn);
    METHOD(join_warp);
    METHOD(join_gravn_extra);
    METHOD(join_attn_set);
    METHOD(join_attn_states);
    METHOD(join_attn_leave);
    METHOD(join_attn_arrive);
    METHOD(join_shape_hold);
    METHOD(join_shoot_far);
    METHOD(join_bootev_session);
    METHOD(join_hold_all_events);
    METHOD(join_anit);
    METHOD(join_mpp_admit);
    METHOD(join_mute_load_npcs);
    METHOD(join_hold_fire);
    METHOD(join_hold_bullets);
    METHOD(join_keep_stamps);
    METHOD(join_grav_dead);
    METHOD(join_body_make);
    METHOD(join_anis);
    METHOD(join_anis_state);
    METHOD(join_cue_ids);
    METHOD(join_ares);
    METHOD(join_undk);
    METHOD(join_porders);
    METHOD(join_gravp_settled);
    METHOD(join_lstn);
    METHOD(join_fobj);
    METHOD(join_srcs);
    METHOD(join_agcb_nav);
    METHOD(join_bnds);
    METHOD(join_omgs);
    METHOD(join_unpaired);
#undef METHOD
#ifdef X4MP_RUST_GATE
    if (x4gate_luaopen_x4lan_gate(L, callbacks, method_count) != 1) {
        return 0;
    }
#endif
#ifdef X4MP_RUST_UI_REPLAY
    /* Only Rust UI replay can service a deferred step. Keep this out of the shared method list. */
    extern int x4step_lua_step_driver(lua_State * L);
    p_lua_pushcclosure(L, x4step_lua_step_driver, 0);
    p_lua_setfield(L, -2, "step_driver");
#endif
    return 1;
}

/* ---- The process's exit ---- */

/* The process's end (ExitProcess: reserved is set; not a FreeLibrary): the crash note's EXIT_NOTE only. */
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)instance;
#ifndef X4MP_RUST_GATE
    if (reason == DLL_PROCESS_DETACH && reserved) {
        crash_note_process_exit();
    }
    return TRUE;
#else
    return x4gate_dll_main(reason, reserved);
#endif
}
#ifdef X4_RUST_BRIDGE
#include "x4/rust_bridge.h" /* what the Rust core calls (docs/NATIVE-RUST.md) */
#include "x4/rust_imports.h" /* what the Rust modules call, after every module (tools/dev/rust_shell.py) */
#endif
