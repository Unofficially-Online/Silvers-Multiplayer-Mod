/* Gravidar: X4's radar pass run inside the gated step, keyed and timed the same on every PC.
 * The radar thread scans sectors and posts has_scanned events beside the simulation; its publish moved per
 * PC, its draws came from an unseeded thread word and its clock was refreshed at random moments.
 * Here the publish is held to the gated frame and joined, each unit apply draws from a word keyed by tick
 * and saved ID, and the thread's game time is synced before each pass. Turn on: native_gate_radar_serial,
 * _radar_rng, _radar_initial_refresh, _gravidar_key_all, _gravidar_time_sync, _gravidar_overlap = 'shadow'
 * (all on). Limits: failures stop the gate (61, 62, 64, 83). History: docs/native/history/gravidar.md */

/* How it works.
 * X4's MoveWorker publishes the radar results and kicks the next pass; that call goes through a thunk to
 * gravidar_defer, which publishes nothing once the session runs. The gate publishes in its own frame
 * (gravidar_frame) or, with the overlap, at the pathing release (gravidar_kick, gravidar_pass_kick) and joins
 * the pass after the pathing join. Slot 7 of the active radar unit is swapped for gravidar_unit, which keys
 * each apply and feeds the shadow copies, the post rows and the contact watch. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/gravidar/gravidar_lua.h.
 *   gravidar_install(seed, initial)       at boot from the boot options; stop 61 when refused
 *   gravidar_defer(worker, reset)         called by X4's MoveWorker (thunk slot 704) in place of its publish
 *   gravidar_unit(unit, queue, result)    called by X4 through the active unit's slot 7, Gravidar thread
 *   gravidar_frame, gravidar_kick         MoveWorker frame: publish the gated pass (and wait, no overlap)
 *   gravidar_pass_kick, gravidar_join     path_release: publish at the release, join after it; stop 62
 *   gravidar_hold_end()                   after the pathing join: 'after' lets the pass run, 'shadow' closes
 *   gravidar_boot_drain()                 boot phase 3 entry, before frame 1; stop 83
 *   gravidar_register(actor), _with       fixture actors' units (also creation/registry_native.h,
 *                                         session/snapshot_fixture.h); stop 64
 *   gravidar_key_arm, gravidar_time_arm   lua_gravidar_key / _time, UI thread before load
 *   gravidar_overlap_arm, _first_arm      lua_gravidar_overlap, before the first admitted frame
 *   gravidar_key_status, gravidar_overlap_status   the GRAVIDAR_KEY and GRAVIDAR_OVERLAP rows
 *   gravidar_watch_add, _row_text, _set_text, _status   lua_gravidar_watch* (diagnostic)
 *   gravidar_restore()                    at the stop: gravidar_players, gravidar_shadow, then this module */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_radar_serial            default on: the gated publish (boot option bit 37)
 *   native_gate_radar_rng               default on: the fixture actors' draws keyed (bit 38)
 *   native_gate_radar_initial_refresh   default on: the fixture units' times at registration (bit 39)
 *   native_gate_gravidar_key_all        default on: every unit apply keyed
 *   native_gate_gravidar_time_sync      default on: the radar thread's game time synced before each pass
 *   native_gate_gravidar_overlap        'shadow' (default) | 'early' | 'pass' | 'before' | 'after'
 *   native_gate_gravidar_first          candidate, excluded: publish before the route calculator's drain
 *   native_gate_gravidar_watch          diagnostic: the contact sets of up to 8 saved IDs, per apply
 * Stops: 61 (install), 62 (frame, kick or join), 64 (registration), 83 (keys, time or boot drain). */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/scripts/radar/gravidar/fixture.h  fixture actors: contact sets, unit times, registration
 *   determinism/scripts/radar/gravidar/frame.h    the worker's wait, the radar thread's clock and word, the frame
 *   determinism/scripts/radar/gravidar/overlap.h  the overlap: the pass beside the pathing pass
 *   determinism/scripts/radar/gravidar/boot.h     the boot drain and the deferred publish
 *   determinism/scripts/radar/gravidar/applies.h  the fixture actors' applies; a unit's portable key
 *   determinism/scripts/radar/gravidar/watch.h    the contact watch (diagnostic)
 *   determinism/scripts/radar/gravidar/keyed.h    the keyed apply and X4's call of slot 7
 *   determinism/scripts/radar/gravidar/install.h  install and restore */

/* ---- Sites and state ---- */

#include <tlhelp32.h>
#define GRAVIDAR_WORD 0xef45d8u
#define GRAVIDAR_PUBLISH X4_RVA_GRAVIDAR_PUBLISH_RESULTS
#define GRAVIDAR_UNIT_ENTRY 0x2c67648u
#define GRAVIDAR_UNIT_APPLY 0x10acd70u
typedef void (*gravidar_publish_fn)(void *, unsigned char);
typedef void (*gravidar_unit_fn)(void *, void *, void *);
#define GRAVIDAR_CONTACT_LIMIT 256u
typedef struct {
    unsigned present, count;
    uint64_t ids[GRAVIDAR_CONTACT_LIMIT];
} gravidar_contacts;
/* Read-only copies of old/input/applied primary and secondary sets, followed by
 * the two native added-contact sets. Raw IDs are local diagnostics, not hashes. */
typedef struct {
    uint64_t tick, calls, time, before[3], after[3], rng_before, rng_after;
    gravidar_contacts contacts[8];
} gravidar_sample;
/* The install (boot), the frame counters (MoveWorker), the fixture actors' samples (UI thread at
 * registration, Gravidar thread in gravidar_unit); failures from every thread (Interlocked). */
static gravidar_sample gravidar_samples[ACTOR_CAPACITY];
static uint64_t gravidar_original_word, gravidar_patched_word, gravidar_frames, gravidar_waits,
        gravidar_timeouts, gravidar_calls;
static volatile LONG64 gravidar_failures;
static uint64_t gravidar_contacts_truncated;
static volatile LONG gravidar_in_frame;
static int gravidar_installed, gravidar_unit_installed, gravidar_restored;
static int gravidar_seeded, gravidar_initial;
static void *gravidar_initialized[ACTOR_CAPACITY];
static uint64_t gravidar_initial_before[ACTOR_CAPACITY][3], gravidar_initial_after[ACTOR_CAPACITY][3];
static unsigned gravidar_inits;

#include "determinism/scripts/radar/gravidar/fixture.h"
#include "determinism/scripts/radar/gravidar/frame.h"
#include "determinism/scripts/radar/gravidar/overlap.h"
#include "determinism/scripts/radar/gravidar/boot.h"
#include "determinism/scripts/radar/gravidar/applies.h"
#include "determinism/scripts/radar/gravidar/watch.h"
#include "determinism/scripts/radar/gravidar/keyed.h"
#include "determinism/scripts/radar/gravidar/install.h"
