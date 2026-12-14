/* Sample profile: a stack sampler of the simulation thread: inside which X4 functions a step's time goes.
 * Frame timing says how long a step takes; this says where: by function, X4 call site and gate function.
 * Use it in performance runs: the perfhw and perffar scenarios and the release check's --sample-ms use it.
 * Turn on: native_gate_sample_profile = period in ms, 1..50 (diagnostic, off by default).
 * Limits: it pauses the sampled thread for each walk. Read only. A fault while it is paused could hang X4.
 * History: docs/native/history/sample_profile.md */

/* How it works.
 * A sampler thread wakes every period while the gate runs admitted steps. It suspends the simulation thread,
 * walks up to SPROF_DEPTH frames with RtlVirtualUnwind over the function tables found at arming, and resumes
 * it. Nothing that takes a loader, heap or gate lock runs while the thread is suspended. Then it counts the
 * sample: per mark (an X4 function on the stack), the innermost X4 code, the gate's own functions and their
 * callers, and the leaf's module. Samples inside the simulation window also count as step. */

/* Entry points (Lua methods registered in core/gate.c; caller tools/dev/native_gate_probe.lua).
 * The gate.* methods are in diagnostics/census/sample_profile/sample_profile_lua.h.
 *   sprof_arm(period)          gate.sample_profile(ms): on the UI thread, the sampler thread starts
 *   sprof_spike_us             gate.sample_spike_ms(S): spike rows for steps of at least S ms
 *   sprof_spike_row(out, n)    gate.sample_spike(): the next spike row (SAMPLE_SPIKE), the UI thread's drain
 *   sprof_other                gate.sample_profile_thread(name): follow the region or traffic thread instead
 *   sprof_status, sprof_row    gate.sample_profile_status(), gate.sample_profile_row(i) (SAMPLE_PROFILE_ROW)
 *   sprof_restore()            core/gate.c early at the stop: the sampler ends after its current sample */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_sample_profile          diagnostic, off: the period in ms
 *   native_gate_sample_spike_ms         diagnostic, off: spike rows from this step length (ms)
 *   native_gate_sample_profile_thread   diagnostic, off: 'region' | 'traffic', another thread to sample
 *   native_gate_sample_profile_rows, _dumps   diagnostic, off: rows at a stride or at ticks (the probe's)
 *   Stop reason: none.
 *   Status: sprof_status, the row sample_profile_status; sprof_row and sprof_spike_row, the rows that
 *   tools/dev/census_profile.py, attn_split.py and perf_far.py parse by their keys. */

/* Parts, in include order (each needs only the ones above it):
 *   diagnostics/census/sample_profile/marks.h     the X4 functions counted by name
 *   diagnostics/census/sample_profile/walk.h      the sampled thread, the module tables, the stack walk
 *   diagnostics/census/sample_profile/tally.h     counting one sample
 *   diagnostics/census/sample_profile/spikes.h    the samples of a long step as one row
 *   diagnostics/census/sample_profile/sampler.h   one sample, and the sampler thread
 *   diagnostics/census/sample_profile/arm.h       arming and the stop
 *   diagnostics/census/sample_profile/rows.h      the status row and the rows */

/* ---- Shared by the parts ---- */

#define SPROF_MODULES 512u        /* modules whose function tables are kept */
#define SPROF_DEPTH 48u           /* frames walked per sample */
#define SPROF_INNER 4096u /* power of two */
#define SPROF_TOP 64u             /* rows of each top list */
#define SPROF_SITE 0x80000000u    /* an inner key that is an X4 call site, not a function start */
/* A loaded module and its function table. */
typedef struct {
    uintptr_t base, end;
    const RUNTIME_FUNCTION *table;
    DWORD count;
} sprof_module;
/* An X4 function counted by name: samples with it on the stack, and those inside a step. */
typedef struct {
    uint32_t rva;
    const char *label;
    uint64_t count, step;
} sprof_mark;

#include "diagnostics/census/sample_profile/marks.h"

/* ---- State ---- */

/* The module tables, filled at arming on the UI thread: X4's and the gate DLL's index among them. */
static sprof_module sprof_modules[SPROF_MODULES];
static unsigned sprof_module_count, sprof_x4 = UINT_MAX, sprof_self = UINT_MAX;
/* One counted key. The tables and counters are written by the sampler thread only; the UI thread reads them
 * for rows without a lock, so a value may be one sample old. */
typedef struct {
    uint32_t key;
    uint64_t count, step;
} sprof_count;
static sprof_count sprof_inner[SPROF_INNER], sprof_top[SPROF_TOP];
static unsigned sprof_top_count;
static volatile uint64_t sprof_samples, sprof_step, sprof_walked, sprof_leaf_x4, sprof_leaf_gate,
        sprof_leaf_other, sprof_leaf_unknown, sprof_truncated, sprof_unwalked, sprof_faults, sprof_failed,
        sprof_dropped, sprof_frames, sprof_pause_us, sprof_pause_max_us;
/* Arming and the sampler thread: UI thread. The target's handle and TEB: the sampler thread after arming. */
static unsigned sprof_period_ms;
static int sprof_armed;
static const char *sprof_stage = "idle";
static HANDLE sprof_thread, sprof_stop_event, sprof_target;
static unsigned char *sprof_teb;
static CONTEXT sprof_context; /* the sampler thread's only; CONTEXT is 16-byte aligned */
static uintptr_t sprof_pcs[SPROF_DEPTH];
/* NtQueryInformationThread's ThreadBasicInformation. */
typedef struct {
    LONG exit_status;
    PVOID teb;
    PVOID process, thread;
    ULONG_PTR affinity;
    LONG priority, base_priority;
} sprof_thread_info;
typedef LONG(NTAPI *sprof_query_fn)(HANDLE, int, PVOID, ULONG, PULONG);
static sprof_query_fn sprof_query;
static DWORD sprof_target_id;
static volatile uint64_t sprof_retargets;
/* Another thread to sample instead, set after arming by native_gate_sample_profile_thread: one of the two
 * passes the gate joins (determinism/physics/mass_traffic.h). It answers the thread's ID, 0 when not seen
 * yet, and whether its pass runs; step counts are then the samples taken while the pass ran. */
static DWORD (*volatile sprof_other)(int *busy);
/* The sampler thread's: when the other thread's current pass was first seen busy (spikes). */
static uint64_t sprof_other_started;

#include "diagnostics/census/sample_profile/walk.h"
#include "diagnostics/census/sample_profile/tally.h"
#include "diagnostics/census/sample_profile/spikes.h"
#include "diagnostics/census/sample_profile/sampler.h"
#include "diagnostics/census/sample_profile/arm.h"
#include "diagnostics/census/sample_profile/rows.h"
