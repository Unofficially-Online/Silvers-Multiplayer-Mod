/* Gravidar shadow: the radar pass runs beside the pathing pass, and pathing reads every radar unit as it was
 * at the radar pass's publish, so neither pass waits for the other and both PCs read the same units.
 * The avoidance refresh's lookup gets a copy of the unit, taken on first read, first write or replace.
 * Turn on: native_gate_gravidar_overlap = 'shadow' (on in every session; off in mixed Windows and Linux
 * sessions, tools/build_play_overlay.py). Limits: a copy that cannot be made stops the gate (stop 62).
 * History: docs/native/history/gravidar_shadow.md */

/* How it works.
 * From the publish to the pathing join a window is open. Before the radar pass writes a unit, or replaces an
 * active one, the unit's time and contacts are copied into a side table keyed by (ID, unit). The refresh's
 * lookup returns a stand-in unit that holds the copy, taken now when the pass has not touched the unit yet.
 * The table is emptied at the next window. A census of the lookup's other callers and a verify of the copies
 * check live what this rests on; they only count. */

/* Entry points (callers in gravidar.h unless named).
 *   gshadow_install()                         gravidar_overlap_arm('shadow'), UI thread before frame 1
 *   gshadow_window_open()                     the publish, MoveWorker, the worker lock held
 *   gshadow_window_close()                    the pathing join (gravidar_hold_end), MoveWorker
 *   gshadow_cow(unit)                         the unit apply hook, Gravidar thread, before X4 writes the unit
 *   gshadow_lookup(worker, id)                called by X4: the avoidance refresh's lookup, pathing jobs
 *   gshadow_replacing(old, worker, object)    called by X4: the passive-unit maker's create path
 *   gshadow_entry_hook(worker, id)            called by X4: the lookup's entry, any thread (the census)
 *   gshadow_verify(worker)                    after the Gravidar join, MoveWorker, every 4th window
 *   gshadow_status(out, capacity)             the tail of the GRAVIDAR_OVERLAP row
 *   gshadow_owned()                           core/gate.c every tick, else the stop text !gshadow_owned()
 *   gshadow_overlaps, gshadow_unpatch_copy    core/gate.c's copy helpers: other modules' pins read X4's bytes
 *   gshadow_restore()                         gravidar.h's restore, at the stop */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_gravidar_overlap   'shadow' (default) arms this module; see gravidar.h for the other modes
 * Stop: 62 (gravidar_failures), when a copy cannot be made. */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/scripts/radar/gravidar_shadow/table.h    the side table of copies, keyed by (ID, unit)
 *   determinism/scripts/radar/gravidar_shadow/window.h   the window from the publish to the pathing join
 *   determinism/scripts/radar/gravidar_shadow/watch.h    the census and the verify (diagnostic, counted only)
 *   determinism/scripts/radar/gravidar_shadow/sites.h    the stub page and X4's three sites
 *   determinism/scripts/radar/gravidar_shadow/install.h  install, restore, ownership, status */

/* ---- Sites, layout and types ---- */

/* The refresh's call of the lookup (worker, id), the bucket lock held. */
#define GSHADOW_READ_SITE X4_RVA_AVOIDANCE_CACHE_REFRESH_UNIT_LOOKUP_SITE
#define GSHADOW_LOOKUP X4_RVA_GRAVIDAR_FIND_UNIT
/* mov dword [rsp+0x20],0x10 opening the create path: rsi node, r13 worker, r14 object */
#define GSHADOW_CREATE_SITE 0x10b2b93u
#define GSHADOW_ACTIVE_VT X4_RVA_ACTIVE_GRAVIDAR_UNIT_VTABLE
#define GSHADOW_ALWAYS_TRUE X4_RVA_STUB_RETURN_TRUE /* the active unit's slot 2 */
#define GSHADOW_PAGE 0x1000u
#define GSHADOW_READ_STUB 0x00u /* jmp [rip]: gshadow_lookup */
/* called from the create site: gshadow_replacing(node's unit, worker, object) */
#define GSHADOW_CREATE_STUB 0x40u
#define GSHADOW_CREATE_STUB_SIZE 39u
#define GSHADOW_ENTRY_STUB 0x80u /* jmp [rip]: gshadow_entry_hook (the lookup's entry, the census) */
#define GSHADOW_TRAMPOLINE 0xa0u /* mov [rsp+8],rbx; jmp [rip]: X4's lookup at +5 */
#define GSHADOW_CODE 0xc0u
#define GSHADOW_CENSUS 64u /* power of two */
#define GSHADOW_VERIFY_EVERY 4u
#define GSHADOW_BUCKETS 16384u
#define GSHADOW_CHUNK (4u << 20)
#define GSHADOW_IDS_MAX (1u << 20) /* contacts of one unit beyond this: refused (a damaged vector) */
typedef void *(*gshadow_lookup_fn)(void *, uint64_t);
typedef struct gshadow_entry {
    struct gshadow_entry *next;
    uint64_t id;
    void *unit; /* a copy: (ID, unit); a pin: (ID, NULL), the unit in pinned */
    void *pinned;
    uint64_t count;
    double time[3];
    volatile LONG written;
    unsigned pad; /* a copy on write took it, or the pass wrote the unit after the close */
    uint64_t ids[];
} gshadow_entry;
typedef struct {
    uint32_t gen, pad;
    gshadow_entry *head;
} gshadow_bucket;
typedef struct gshadow_chunk {
    struct gshadow_chunk *next;
    size_t used, size, pad;
} gshadow_chunk; /* data from +32 */
_Static_assert(sizeof(gshadow_chunk) == 32, "gshadow chunk header");
typedef struct {
    _Alignas(16) unsigned char unit[0xc0];
    int ready;
} gshadow_standin_t;
static const unsigned char gshadow_create_original[8] = {0xc7, 0x44, 0x24, 0x20, 0x10, 0, 0, 0};
/* The lookup's first instruction: mov [rsp+8],rbx. */
static const unsigned char gshadow_entry_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x08};

/* ---- State ---- */

/* The side table: gshadow_lock, exclusive to link and allocate, shared to find. */
static gshadow_bucket *gshadow_table;
static uint32_t gshadow_gen;
static gshadow_chunk *gshadow_chunks, *gshadow_chunk_now;
static SRWLOCK gshadow_lock = SRWLOCK_INIT;
/* The window (Interlocked) and the install (UI thread). */
static volatile LONG gshadow_open, gshadow_active, gshadow_patched;
static int gshadow_installed, gshadow_restored;
static unsigned char *gshadow_page;
/* The sites in the running image (set before the first patch). */
static unsigned char *gshadow_read_at, *gshadow_create_at, *gshadow_entry_at;
static const char *gshadow_stage = "off";
/* X4's lookup past the census: the trampoline (tests: a stand-in). */
static gshadow_lookup_fn gshadow_original;
/* What the census entry runs: the trampoline (tests: a stand-in). */
static gshadow_lookup_fn gshadow_entry_next;
static void *gshadow_gthread; /* the Gravidar thread's TLS slot 0 (gravidar_find_slot), NULL: not found */
/* The watch's counters: the census (any thread, Interlocked) and the verify (MoveWorker). */
typedef struct {
    volatile LONG64 key, calls, active;
} gshadow_census_t; /* key: (rva << 3 | thread class) + 1 */
static gshadow_census_t gshadow_census[GSHADOW_CENSUS];
static volatile LONG64 gshadow_entry_calls, gshadow_own, gshadow_foreign, gshadow_foreign_active,
        gshadow_census_full;
static uint64_t gshadow_verifies, gshadow_verified, gshadow_missed, gshadow_missed_id, gshadow_verify_us,
        gshadow_verify_gone;
static void *gshadow_active_vt; /* X4's active unit vtable (tests: a stand-in) */
/* Counters of the status row: windows and table sizes (MoveWorker, the lock held), copies (Interlocked). */
static uint64_t gshadow_windows, gshadow_entries, gshadow_ids, gshadow_max_entries, gshadow_max_ids,
        gshadow_chunk_count;
static volatile LONG64 gshadow_lookups, gshadow_shadowed, gshadow_cors, gshadow_cows, gshadow_replaced,
        gshadow_pins, gshadow_failures;
/* Each pathing thread's stand-in unit and its scratch for a capture. */
static _Thread_local gshadow_standin_t gshadow_standin;
static _Thread_local uint64_t *gshadow_scratch;
static _Thread_local size_t gshadow_scratch_cap;

#include "determinism/scripts/radar/gravidar_shadow/table.h"
#include "determinism/scripts/radar/gravidar_shadow/window.h"
#include "determinism/scripts/radar/gravidar_shadow/watch.h"
#include "determinism/scripts/radar/gravidar_shadow/sites.h"
#include "determinism/scripts/radar/gravidar_shadow/install.h"
