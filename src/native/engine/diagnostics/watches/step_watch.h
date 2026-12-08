/* Step watch: says why a client stopped reporting, from a thread of its own (on in every session).
 * The gate's own log rows come from the Lua UI, which runs on the hung threads, so a hang leaves no trace
 * there. When X4 holds the main thread past the threshold, STEP_HANG lines go into the crash note.
 * Turn on: native_gate_step_watch = 2000 ms in every session (needs native_gate_crash_note); false: off.
 * Limits: reads only. It suspends a thread only for GetThreadContext. At most 64 hangs a process are written.
 * History: docs/native/history/step_watch.md */

/* How it works.
 * The main thread marks where it is: in X4's frame, in X4's main loop, in the gate's own code, or waiting for
 * the relay, which never counts. Each mark starts a stretch. The watch thread polls every 250 ms; a stretch
 * of the threshold or longer is a hang, with STEP_HANG lines at 1, 2, 4, 8, 16 and 32 times the threshold and
 * a STEP_HANG_END line. Each sample also writes every thread's CPU and the busiest threads' stacks. From 3 s
 * into a stretch the watch tells the relay the client is alive though busy (NGBUSY). */

/* Entry points (callers named).
 * The gate.* methods are in diagnostics/watches/step_watch/step_watch_lua.h.
 *   swatch_arm(threshold_ms)   lua_step_watch: the probe at load, again after a UI reload
 *   swatch_mark(where, load)   core/gate.c gate_original_once and gate_tick: who has the main thread now
 *   swatch_wait(), swatch_waited()   core/gate.c, core/net/lookahead.h, presentation/render/render_frames.h:
 *                              around a blocking wait for the relay, which is never a hang
 *   swatch_main()              the watch's own thread: one swatch_poll every 250 ms
 *   swatch_status(out, size)   lua_step_watch_status */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_step_watch   on in every session: 2000, the threshold in ms (500..600000); false: off
 *   The busy notice to the relay (NGBUSY, session/leave.h) is part of this watch: no switch of its own.
 *   Stop reason: none.
 *   Status: swatch_status (gate.step_watch_status). The crash note's STEP_HANG, STEP_HANG_THREADS,
 *   STEP_HANG_THREAD, STEP_HANG_END and TEARDOWN_SAMPLE lines are parsed by tools and tests. */

/* Parts, in include order (each needs only the ones above it):
 *   diagnostics/watches/step_watch/marks.h     where the main thread is: the marks and the relay's wait
 *   (the state shared by the parts, in this file)
 *   diagnostics/watches/step_watch/stacks.h    the module table, a frame's name, a thread's stack
 *   diagnostics/watches/step_watch/figures.h   the process's memory, I/O and CPU, the wall clock
 *   diagnostics/watches/step_watch/threads.h   every thread of the process: CPU times, names, the loaders
 *   diagnostics/watches/step_watch/lines.h     the crash note's lines: hangs, every thread, teardown
 *   diagnostics/watches/step_watch/poll.h      the poll and the busy notice, the thread, arming, status */

#include <psapi.h>
#include "diagnostics/watches/step_watch/marks.h"

/* ---- Shared by the parts ---- */

typedef struct {
    uintptr_t base, end;
    char name[40];
} swatch_module;
typedef struct {
    DWORD id;
    HANDLE handle;
    unsigned char *teb;
} swatch_thread;
typedef struct {
    uint64_t ws, peak_ws, commit, faults, avail_phys, load;
    uint64_t io_read, io_write, io_other, io_reads, io_writes;
    uint64_t kernel, user, main_cpu, frame_cpu; /* 100 ns */
    int64_t at; /* performance counter */
} swatch_figures;
/* The module table (the watch thread, at arming and at each gate start) and the two watched threads. */
static swatch_module swatch_modules[SWATCH_MODULES];
static unsigned swatch_module_count;
static swatch_thread swatch_threads[2]; /* 0 main, 1 the UI thread (X4's MoveWorker) */
/* Arming (the probe's Lua thread). */
static unsigned swatch_threshold_ms;
static int swatch_armed;
static const char *swatch_stage = "off";
static HANDLE swatch_handle, swatch_stop_event;
/* The status's counts: the watch thread writes (interlocked), the UI thread reads. */
static volatile LONG64 swatch_hangs, swatch_logged, swatch_lines, swatch_longest_ms, swatch_samples,
        swatch_failed, swatch_faults, swatch_polls;
/* The watch thread's own state. */
static int swatch_was_active, swatch_have_base, swatch_open;
static int64_t swatch_open_since;
static uint64_t swatch_open_tick, swatch_open_ms;
static unsigned swatch_open_samples, swatch_open_next;
static swatch_figures swatch_base;
static CONTEXT swatch_context; /* 16-byte aligned by its type */
static uintptr_t swatch_pcs[SWATCH_DEPTH];
static char swatch_line[4096];
/* Windows functions resolved at arming (psapi, ntdll). */
typedef BOOL(WINAPI *swatch_enum_fn)(HANDLE, HMODULE *, DWORD, LPDWORD);
typedef DWORD(WINAPI *swatch_name_fn)(HANDLE, HMODULE, LPSTR, DWORD);
typedef BOOL(WINAPI *swatch_memory_fn)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
typedef LONG(NTAPI *swatch_query_fn)(HANDLE, int, PVOID, ULONG, PULONG);
static swatch_memory_fn swatch_memory;
static swatch_query_fn swatch_query;
typedef LONG(NTAPI *swatch_system_fn)(ULONG, PVOID, ULONG, PULONG);
static swatch_system_fn swatch_system;
/* The shape order's view of the asset loader (determinism/physics/shape_order.h, included later). */
static void sorder_hang_base(void);
static int sorder_hang_text(char *out, size_t capacity);
/* The relay's busy notice (session/leave.h, included later). */
static int leave_busy_tell(uint64_t tick, uint64_t ms);
/* The busy notice: from 3 s into a stretch, once a second, up to 120 s (the watch thread). */
#define SWATCH_BUSY_AFTER_MS 3000u
#define SWATCH_BUSY_EVERY_MS 1000u
#define SWATCH_BUSY_MAX_MS 120000u
static int64_t swatch_busy_at; /* the performance counter of the last busy notice */
static volatile LONG64 swatch_busy_sent;
#include "diagnostics/watches/step_watch/stacks.h"
#include "diagnostics/watches/step_watch/figures.h"
#include "diagnostics/watches/step_watch/threads.h"
#include "diagnostics/watches/step_watch/lines.h"
#include "diagnostics/watches/step_watch/poll.h"
