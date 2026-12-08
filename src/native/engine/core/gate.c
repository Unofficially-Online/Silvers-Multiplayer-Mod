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

/* ---- The frame call ---- */

/* X4's call of FrameTick in its main loop, the word that holds it, FrameTick, the clocks, the frame table. */
#define CALL_RVA 0x12ae9d2u
#define WORD_RVA 0x12ae9d0u
#define TICK_RVA 0xfa2d70u
#define GAME_RVA 0x6b60e38u
#define REAL_RVA 0x6b60e40u
#define SPEED_RVA 0x6b60e60u
#define TABLE_RVA 0x6cf1570u
/* The running build's full SHA-256 (x4/builds.h; X4 9.00: 19750a65...6891). */
#define EXE_SHA (x4_builds[x4_build].sha256)
#define CALL_SHA "119ee2003ab898668e3e485723f196ff83e43d99b3e8f26f1394c59b24541d26"
#define TICK_SHA "238662a6fc129b269aec1dbf9fff25fe1aa80138c8fc3be6f996dd65921f30e7"

/* ---- Session state ---- */

/* The gate's counters (gate.poll copies them): steps issued and completed, clocks, the stop. */
typedef struct {
    uint64_t issued, completed, waits, report_tick;
    double game, real, wait_game_delta, max_dt_error;
    uint32_t active, reason, restored, slot;
} gate_stats;
static gate_stats stats;
static unsigned char *image, *thunk;

/* ---- The X4 library (it needs image and thunk) ---- */

#include "x4/builds.h"
#include "x4/x4.h" /* the X4 library: value handles, getters, named X4 functions */
#include "x4/thunk_page.h"
#include "x4/thunk_unwind.h"

/* ---- Session state: the frame call's word, the relay link, the wire ---- */

static uint64_t original_word, patched_word;
static SOCKET connection = INVALID_SOCKET;
static char secret[33], digest[65];
static char proposal[9] = "00000000", inputs[2][9] = {"00000000", "00000000"};
/* Protocol 2 (two clients) is the default; 3 (gate.wire) carries blobs for more. Pair features need 2. */
static unsigned wire_version = 2, wire_clients = 2;
/* Protocol 4 (core/net/lookahead.h): a permit window of k ticks over protocol 3 (gate.lookahead). */
static unsigned wire_lookahead;
static void peer_close(void); /* opt-in peer links (core/net/peer.h): their socket closes with the relay's */
static char blob_proposal[GATE_BLOB_HEX_MAX + 1], blob_staged[GATE_BLOB_HEX_MAX + 1];
static char blob_inputs[GATE_CLIENTS_MAX][GATE_BLOB_HEX_MAX + 1];
static uint64_t blob_staged_tick;
static int blob_staged_set;
static int wire_pair(void) {
    return wire_version == 2 && wire_clients == 2;
}
static DWORD ui_thread, main_thread;
static unsigned timeout_ms;
static int installed, used;

/* ---- Check turns ---- */

static unsigned gate_check_stride = 1; /* gate.check_stride: measurement only */
/* The ten modules whose checks read the most code check at every Nth gate tick, each at another one.
 * Every other check, every failure counter and gate_sites_owned stay on every tick (docs/OVERHEAD.md). */
#define GATE_CHECK_TURNS 16u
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
static unsigned gate_check_turns = GATE_CHECK_TURNS;
static uint64_t
        gate_check_calls; /* gate ticks with checks (also before the first step and in render-only frames) */
static int check_turn(unsigned k) {
    return gate_check_turns <= 1 || (gate_check_calls + k) % gate_check_turns == 0;
}
/* determinism/flight/solver_init.h: its 2,299 sites, its windows 16 a tick as before */
#define SINIT_OWNED_DUE check_turn(CHECK_TURN_SINIT)

/* ---- The serial pathing pass ---- */

static double previous_game;
static unsigned __int128 path_original, path_patched;
static int path_installed, path_restored;
static uint64_t path_joins;
static unsigned path_options;
static uint64_t rng_seeds;
/* Open from a pass's release to its join: another thread running then is one of its batch jobs. */
static volatile LONG path_pass_open;
enum {
    PATH_THREAD_NONE,
    PATH_THREAD_MOVEWORKER,
    PATH_THREAD_MAIN,
    PATH_THREAD_PASS,
    PATH_THREAD_OTHER
};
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
/* ---- Snapshot boot ---- */

/* The boot owns the fixed dt itself; never with the older fixed-tick DLL.
 * Phases: 0 menu, 1 load requested, 2 loading seen, 3 first live frame admitted. */
static int boot_mode, boot_phase, boot_adopted, dt_installed, dt_restored;
static uint64_t saved_dt_bits, fixed_dt_bits;
static ULONGLONG boot_started;
/* The longest from the gate's start to the end of the save load: a busy save takes minutes. Past it the gate
 * stops at the next boot frame (26); the load-time keying modules take it as their bound too. */
#define BOOT_LIMIT_MS 600000ULL
static ULONGLONG boot_limit_ms(void);
/* A busy save's first Gravidar pass makes every contact at once: the first steps' waits allow more. */
#define FIRST_STEPS 300u
#define FIRST_STEP_WAIT_MS 30000u
/* A hot joiner's first steps follow its own load: the same allowance from its save tick on. */
#define STEP_WAIT_MS(normal) \
    (stats.issued < join_tick_base() + FIRST_STEPS ? FIRST_STEP_WAIT_MS : (unsigned)(normal))
static uint64_t boot_options;
static unsigned remote_port;
/* The relay's address in network order: loopback unless native_gate_relay_host set one before the start. */
static uint32_t relay_address;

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
static volatile LONG rf_frame_open;
static BOOL rf_path_release(HANDLE semaphore, LONG count, LPLONG previous);
static void rf_worker_end(void);
static void rf_slot10_done(int64_t ticks);
static void rf_restore(void);
/* Midstep frames (presentation/render/render_midstep.h): drawn between the pathing join and the simulation.
 * The main thread writes the periods (QPC units); rmid_open while the MoveWorker draws one. */
static volatile LONG rmid_open;
static volatile LONG64 rmid_period; /* the steps' period, a moving mean */
static volatile LONG64 rmid_unit; /* the display clock's step unit under 'even' pacing; 0 none */
static volatile LONG64 rmid_unit_gap; /* the same for the gap after the running step; 0: rmid_unit */
static volatile LONG64 rmid_window_mean_us; /* the last second's mean step period; 0 until it has enough */
static double rmid_s;
static int64_t rmid_present;
enum {
    RMID_PRESENT_STEP,
    RMID_PRESENT_RENDER,
    RMID_PRESENT_MID
};
static int rmid_installed;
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

/* While a module's code patch is in place, reads through hash_ok, read_local and sample_read see X4's
 * original bytes, so other modules' pins keep passing in either arming order. Defined after the modules. */
static int fp_patch_overlaps(const void *source, size_t bytes);
static void fp_patch_view(const void *source, void *copy, size_t bytes);
/* A pin that passed keeps the bytes it hashed: a later check of equal bytes passes without hashing again.
 * Only passes are kept, never replaced, within the limits below; the copies live for the process. */
#define HASH_KEPT_SLOTS 4096u /* power of two */
#define HASH_KEPT_PROBES 32u
#define HASH_KEPT_BYTES (1u << 20)
#define HASH_KEPT_TOTAL (32u << 20)
typedef struct {
    const void *data;
    unsigned char *bytes;
    ULONG length;
    char expected[65];
} hash_kept_t;
static hash_kept_t hash_kept_table[HASH_KEPT_SLOTS];
static SRWLOCK hash_kept_lock = SRWLOCK_INIT;
static volatile LONG64 hash_calls, hash_kept_hits, hash_hashed, hash_kept_full;
static uint64_t hash_kept_bytes; /* under hash_kept_lock */
static unsigned hash_kept_slot(const void *data, ULONG length) {
    const uint64_t x = ((uint64_t)(uintptr_t)data ^ ((uint64_t)length << 48)) * 0x9e3779b97f4a7c15ULL;
    return (unsigned)(x >> 52) & (HASH_KEPT_SLOTS - 1u);
}
/* 1: bytes [data, data+length) equal a kept copy that hashed to expected. */
static int hash_kept_match(const void *where, const void *bytes, ULONG length, const char *expected) {
    int ok = 0;
    AcquireSRWLockShared(&hash_kept_lock);
    for (unsigned n = 0, h = hash_kept_slot(where, length); n < HASH_KEPT_PROBES;
         n++, h = (h + 1u) & (HASH_KEPT_SLOTS - 1u)) {
        const hash_kept_t *e = &hash_kept_table[h];
        if (!e->bytes) {
            break;
        }
        if (e->data == where && e->length == length && !strcmp(e->expected, expected)) {
            ok = !memcmp(e->bytes, bytes, length);
            break;
        }
    }
    ReleaseSRWLockShared(&hash_kept_lock);
    return ok;
}
static void hash_kept_add(const void *where, const void *bytes, ULONG length, const char *expected) {
    if (!length || length > HASH_KEPT_BYTES || strlen(expected) != 64) {
        return;
    }
    unsigned char *copy = malloc(length);
    if (!copy) {
        return;
    }
    memcpy(copy, bytes, length);
    AcquireSRWLockExclusive(&hash_kept_lock);
    for (unsigned n = 0, h = hash_kept_slot(where, length); n < HASH_KEPT_PROBES;
         n++, h = (h + 1u) & (HASH_KEPT_SLOTS - 1u)) {
        hash_kept_t *e = &hash_kept_table[h];
        if (e->bytes && e->data == where && e->length == length && !strcmp(e->expected, expected)) {
            break; /* kept already */
        }
        if (e->bytes) {
            continue;
        }
        if (hash_kept_bytes + length > HASH_KEPT_TOTAL) {
            break;
        }
        e->data = where;
        e->length = length;
        memcpy(e->expected, expected, 65);
        e->bytes = copy;
        copy = NULL;
        hash_kept_bytes += length;
        break;
    }
    ReleaseSRWLockExclusive(&hash_kept_lock);
    if (copy) {
        free(copy);
        InterlockedIncrement64(&hash_kept_full);
    }
}
static int hash_ok(const void *data, ULONG length, const char *expected) {
    BCRYPT_ALG_HANDLE a = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    unsigned char raw[32];
    char hex[65];
    int ok = 0;
    unsigned char *view = NULL;
    const void *where = data;
    InterlockedIncrement64(&hash_calls);
    /* A pin inside the image: the running build's hash of it (x4/builds.h; the 9.00 hash on 9.00). */
    if (x4_build && image && (const unsigned char *)data >= image &&
        (const unsigned char *)data < image + x4_builds[x4_build].image_size) {
        expected = x4_pin_sha((size_t)((const unsigned char *)data - image), length, expected);
    } else if (x4_build) { /* a module's own copy of image bytes */
        expected = x4_pin_sha_copy(length, expected);
    }
    if (fp_patch_overlaps(data, length)) {
        if (!(view = malloc(length))) {
            return 0;
        }
        memcpy(view, data, length);
        fp_patch_view(data, view, length);
        data = view;
    }
    if (expected && hash_kept_match(where, data, length, expected)) {
        InterlockedIncrement64(&hash_kept_hits);
        free(view);
        return 1;
    }
    InterlockedIncrement64(&hash_hashed);
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) {
        goto done;
    }
    if (BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0) < 0) {
        goto done;
    }
    if (BCryptHashData(h, (PUCHAR)data, length, 0) < 0 || BCryptFinishHash(h, raw, 32, 0) < 0) {
        goto done;
    }
    hex32(raw, hex);
    ok = strcmp(hex, expected) == 0;
    if (ok) {
        hash_kept_add(where, data, length, expected);
    }
done:
    if (h) {
        BCryptDestroyHash(h);
    }
    if (a) {
        BCryptCloseAlgorithmProvider(a, 0);
    }
    free(view);
    return ok;
}
/* ---- The declared state's digest ---- */

/* gate.sha256: the probe's per-tick digest, as X4LAN_SHA256.digest, without pure Lua's cost.
 * UI thread only; the algorithm handle stays open for the process. */
static BCRYPT_ALG_HANDLE digest_alg;
static int digest_hex(const void *data, size_t length, char out[65]) {
    BCRYPT_HASH_HANDLE h = NULL;
    unsigned char raw[32];
    int ok = 0;
    if (length > 0xffffffffu) {
        return 0;
    }
    if (!digest_alg && BCryptOpenAlgorithmProvider(&digest_alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) {
        digest_alg = NULL;
        return 0;
    }
    if (BCryptCreateHash(digest_alg, &h, NULL, 0, NULL, 0, 0) >= 0 &&
        BCryptHashData(h, (PUCHAR)data, (ULONG)length, 0) >= 0 && BCryptFinishHash(h, raw, 32, 0) >= 0) {
        hex32(raw, out);
        ok = 1;
    }
    if (h) {
        BCryptDestroyHash(h);
    }
    return ok;
}

/* ---- Verify X4 ---- */

/* The executable on disk: its size and SHA-256 are the running build's. */
static int file_ok(void) {
    WCHAR path[32768];
    DWORD n = GetModuleFileNameW(NULL, path, 32768), got;
    if (!n || n >= 32768) {
        return 0;
    }
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                           NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    LARGE_INTEGER size;
    BCRYPT_ALG_HANDLE a = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    unsigned char buffer[65536], raw[32];
    char hex[65];
    int ok = 0;
    if (!GetFileSizeEx(f, &size) || (unsigned long long)size.QuadPart != x4_builds[x4_build].size) {
        goto done;
    }
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0 ||
        BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0) < 0) {
        goto done;
    }
    for (;;) {
        if (!ReadFile(f, buffer, sizeof(buffer), &got, NULL)) {
            goto done;
        }
        if (!got) {
            break;
        }
        if (BCryptHashData(h, buffer, got, 0) < 0) {
            goto done;
        }
    }
    if (BCryptFinishHash(h, raw, 32, 0) < 0) {
        goto done;
    }
    hex32(raw, hex);
    ok = strcmp(hex, EXE_SHA) == 0;
done:
    if (h) {
        BCryptDestroyHash(h);
    }
    if (a) {
        BCryptCloseAlgorithmProvider(a, 0);
    }
    CloseHandle(f);
    return ok;
}
/* The running build by its PE timestamp and image size, at the DLL's load: features armed early use it.
 * verify() checks it in full; an unknown executable stays on the 9.00 row, whose pins refuse all features. */
static void x4_select_running(void) {
    const unsigned char *running = (const unsigned char *)GetModuleHandleW(NULL);
    const IMAGE_DOS_HEADER *d = (const IMAGE_DOS_HEADER *)running;
    if (!running || d->e_magic != IMAGE_DOS_SIGNATURE || d->e_lfanew < 0 || d->e_lfanew > 4096) {
        return;
    }
    const IMAGE_NT_HEADERS64 *n = (const IMAGE_NT_HEADERS64 *)(running + d->e_lfanew);
    if (n->Signature != IMAGE_NT_SIGNATURE || n->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) {
        return;
    }
    for (unsigned i = 0; i < X4_BUILDS; i++) {
        if (n->FileHeader.TimeDateStamp == x4_builds[i].timestamp &&
            n->OptionalHeader.SizeOfImage == x4_builds[i].image_size) {
            x4_build = i;
        }
    }
}
/* At the start: the build by its PE timestamp, image size, file size and SHA-256, the frame call's pins. */
static int verify(void) {
    image = (unsigned char *)GetModuleHandleW(NULL);
    IMAGE_DOS_HEADER *d = (IMAGE_DOS_HEADER *)image;
    if (d->e_magic != IMAGE_DOS_SIGNATURE || d->e_lfanew < 0 || d->e_lfanew > 4096) {
        return 0;
    }
    IMAGE_NT_HEADERS64 *n = (IMAGE_NT_HEADERS64 *)(X4P(d->e_lfanew));
    if (n->Signature != IMAGE_NT_SIGNATURE || n->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) {
        return 0;
    }
    /* Any other executable is refused. */
    unsigned which = X4_BUILDS;
    for (unsigned i = 0; i < X4_BUILDS; i++) {
        if (n->FileHeader.TimeDateStamp == x4_builds[i].timestamp) {
            which = i;
        }
    }
    if (which == X4_BUILDS || n->OptionalHeader.SizeOfImage != x4_builds[which].image_size) {
        return 0;
    }
    x4_build = which;
    if (!file_ok()) {
        x4_build = 0;
        return 0;
    }
    return hash_ok(X4P(0x12ae9c7), 24, CALL_SHA) && hash_ok(X4P(TICK_RVA), 32, TICK_SHA);
}

/* ---- The gate's own patch sites: the frame call, the pathing release, the fixed dt ---- */

/* Each write is a compare-and-swap: a word that is not what we expect is never overwritten. */
static int swap_word(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(WORD_RVA), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(WORD_RVA)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(WORD_RVA), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(WORD_RVA), 8);
    return actual == expected;
}
static int swap_path(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(0xef4610), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(0xef4610)), expected, value);
    VirtualProtect(X4P(0xef4610), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(0xef4610), 16);
    return actual == expected;
}
static int swap_dt_branch(unsigned short expected, unsigned short value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(0xfa3302), 2, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned short actual = (unsigned short)InterlockedCompareExchange16((volatile SHORT *)(X4P(0xfa3302)),
                                                                         (SHORT)value, (SHORT)expected);
    VirtualProtect(X4P(0xfa3302), 2, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(0xfa3302), 2);
    return actual == expected;
}
/* FrameTick takes a fixed dt when its movie-capture branch is a nop: the branch, and 1/hz in its word. */
static void restore_dt(void) {
    if (!dt_installed) {
        return;
    }
    /* A foreign owner must never be overwritten, including the data word. */
    int branch = swap_dt_branch(0x9066, 0x0874);
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(0x6adfc60)),
                                                             (LONG64)saved_dt_bits, (LONG64)fixed_dt_bits);
    dt_restored = branch && actual == fixed_dt_bits;
    if (dt_restored) {
        dt_installed = 0;
    }
}
static int install_dt(void) {
    if (GetModuleHandleW(L"x4lan_fixedtick_64.dll") || *(unsigned char *)(X4P(0x6adfc58)) ||
        !hash_ok(X4P(0xfa32d2), 58, "a5bc59769a92153bec1c80192aa0d71459768e85442c9c5b8d2c72536701bfd7")) {
        return 0;
    }
    double fixed = gate_tick_dt();
    memcpy(&fixed_dt_bits, &fixed, 8);
    memcpy(&saved_dt_bits, X4P(0x6adfc60), 8);
    if (!isfinite(*(double *)(X4P(0x6adfc60)))) {
        return 0;
    }
    if ((uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(0x6adfc60)), (LONG64)fixed_dt_bits,
                                               (LONG64)saved_dt_bits) != saved_dt_bits) {
        return 0;
    }
    if (!swap_dt_branch(0x0874, 0x9066)) {
        InterlockedCompareExchange64((volatile LONG64 *)(X4P(0x6adfc60)), (LONG64)saved_dt_bits,
                                     (LONG64)fixed_dt_bits);
        return 0;
    }
    dt_installed = 1;
    return 1;
}
/* The dynamic step rate (core/tick_rate.h): the dt word from 1/old to 1/hz, only while it is ours. */
static int trate_dt_write(unsigned hz) {
    if (!dt_installed || !gate_tick_hz_valid(hz)) {
        return 0;
    }
    double d = 1.0 / (double)hz;
    uint64_t bits;
    memcpy(&bits, &d, 8);
    if ((uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(0x6adfc60)), (LONG64)bits,
                                               (LONG64)fixed_dt_bits) != fixed_dt_bits) {
        return 0;
    }
    fixed_dt_bits = bits;
    return 1;
}

/* ---- Boot phases and the UI thread ---- */

static int boot_next(int phase, int loading) {
    if (phase == 1 && loading) {
        return 2;
    }
    if (phase == 2 && !loading) {
        return 3;
    }
    return phase;
}
/* In the boot the MoveWorker becomes the UI thread at the first admitted step: its view selector is 1. */
static int accept_ui(void) {
    DWORD thread = GetCurrentThreadId();
    if (thread == ui_thread) {
        return 1;
    }
    if (boot_mode && boot_phase == 3 && !boot_adopted && stats.issued && thread != main_thread) {
        void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
        if (slots && slots[0] && *((unsigned char *)slots[0] + 0x314) == 1) {
            ui_thread = thread;
            boot_adopted = 1;
            return 1;
        }
    }
    return 0;
}

/* ---- Modules, in dependency order (each needs only what is above it) ---- */

/* Shared guarded native identities; pointer reuse alone is never identity. */
#include "determinism/creation/registry.h"
static void snapshot_import_capture(void *, uint64_t, uint64_t);
static void world_trace_import_capture(void *, uint64_t, uint64_t);
static void transition_import_capture(void *, uint64_t, uint64_t);
static void origin_import_capture(void *, uint64_t, uint64_t);
static void origin_transition_edge(uint64_t);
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
static int read_local_fast;
/* native_gate_play_mode (on in real games): no observer sample tables; keys, digests and captures stay. */
static int gate_play_mode;
static int hex_words(char *, size_t, const uint32_t *, unsigned);
#include "core/seed.h"
#include "diagnostics/traces/solver_scope.h"
#include "diagnostics/traces/request_scope.h"
#include "determinism/creation/world_identity.h"
#include "determinism/random/actor_all.h"
#include "diagnostics/world_trace/world_trace.h"
#include "determinism/flight/flight.h"
#include "determinism/scripts/ai.h"
#include "determinism/scripts/interrupt.h"
#include "core/timer_resolution.h"
#include "core/cpu_home.h" /* the cores with the large L3 cache (native_gate_cpu_home) */
#include "determinism/random/job_rng.h"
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
#include "diagnostics/watches/draw_watch.h"
#include "players/player_timer.h"
#include "determinism/scripts/hazard_check.h" /* the hazard check and warning on the tick grid */
#include "determinism/random/warp_rng.h"
#include "diagnostics/transitions/transition_rows.h"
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
#include "diagnostics/world_trace/world_trace_early.h"
#include "diagnostics/world_trace/world_queue.h"
#include "determinism/scripts/world_wait.h"
#include "diagnostics/world_trace/world_action.h"
#include "diagnostics/world_trace/world_values.h"
#include "diagnostics/world_trace/world_unknown.h"
#include "diagnostics/world_trace/world_values_hooks.h"
#include "determinism/random/world/world_find_rng.h"
#include "diagnostics/world_trace/world_position/world_position.h"
#include "diagnostics/world_trace/world_position/world_position_hooks.h"
#include "determinism/random/world/world_position_rng.h"
#include "determinism/random/world/world_position_rng_pins.h"
#include "determinism/random/world/world_position_rng_config.h"
#include "diagnostics/world_trace/world_position/world_safe_position.h"
#include "players/player_observer.h"
#include "session/snapshot_fixture.h"
#include "diagnostics/traces/solver.h"
#include "diagnostics/traces/request.h"
#include "players/player_fire.h"
#include "players/player_rng.h"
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
/* The portable wire has its own startup bound. */
static ULONGLONG boot_limit_ms(void) {
    return portable_wire_enabled ? portable_wire_startup_ms : BOOT_LIMIT_MS;
}
#include "diagnostics/transitions/transition.h"
#include "players/player_origin_native.h"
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
            unsigned char expected[64] = {0};
            if (!transition_encode(expected, expected + 32, X4P(sites[i]), (void *)transition_transfer, 0,
                                   0) ||
                !thunk_bytes_match(2816, expected, sizeof(expected))) {
                return 0;
            }
        }
    }
    return 1;
}

/* ---- Modules: navigation, the players' slots, presentation ---- */

#include "diagnostics/transitions/player_getup_native.h"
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
#include "determinism/attention/camera_perturb.h"
#include "diagnostics/census/border_census.h" /* what crosses a sector border between scripts */
#include "determinism/attention/camera_offset.h"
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
#ifdef X4MP_RUST_VIEW_POINTS
#include "determinism/attention/view_points/rust.h" /* the Rust port (--rust-view-points) */
#else
#include "determinism/attention/view_points/view_points.h"
#endif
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
#include "determinism/attention/camera_anchor.h"
#include "determinism/physics/mass_traffic.h"
#include "diagnostics/watches/step_watch.h" /* STEP_HANG lines when X4 holds the main thread 2 s or longer */
#include "determinism/attention/region_camera.h"
#include "determinism/physics/weapon_fire.h"
#include "determinism/random/engine_rng.h"
#include "players/slots/pilot_attack.h" /* slot k's attacks are its player's (armed with the fire lease) */
#include "players/factions/faction_notices.h" /* a company notice about player k's ship is player k's */
#include "determinism/random/build_rng.h"
#include "presentation/ui/replay/ui_cargo.h"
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
#include "diagnostics/watches/wreck_watch.h"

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
#include "diagnostics/traces/step_chain_win.h"
/* The flight parameter refresh recomputed next to native (determinism/float/fp_redirect.h; default off). */
#include "determinism/float/fp_redirect_win.h"

/* ---- Function coverage: the Windows side (diagnostics/census/coverage.h; diagnostic) ---- */

/* int3 marks taken by a first vectored handler; the list is coverage.txt next to this DLL (image RVAs).
 * The marked pages are writable while the window lasts. */
static int cov_page_open(uintptr_t address);
/* An entry is foreign when its first 16 bytes differ from X4.exe on disk: some hook patched it.
 * The file is opened once, on the MoveWorker at the window's first tick. */
static HANDLE cov_file = INVALID_HANDLE_VALUE;
static int win_cov_entry_foreign(uintptr_t address) {
    if (cov_file == INVALID_HANDLE_VALUE) {
        WCHAR path[32768];
        DWORD n = GetModuleFileNameW(NULL, path, 32768);
        if (!n || n >= 32768) {
            return 1;
        }
        cov_file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (cov_file == INVALID_HANDLE_VALUE) {
            return 1;
        }
    }
    const IMAGE_NT_HEADERS64 *nt =
            (const IMAGE_NT_HEADERS64 *)(X4P(((const IMAGE_DOS_HEADER *)image)->e_lfanew));
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    const uint32_t rva = (uint32_t)(address - (uintptr_t)image);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (rva < sec[i].VirtualAddress || rva + 16u > sec[i].VirtualAddress + sec[i].SizeOfRawData) {
            continue;
        }
        OVERLAPPED at;
        memset(&at, 0, sizeof(at));
        at.Offset = rva - sec[i].VirtualAddress + sec[i].PointerToRawData;
        unsigned char disk[16];
        DWORD got = 0;
        if (!ReadFile(cov_file, disk, sizeof(disk), &got, &at) || got != sizeof(disk)) {
            return 1;
        }
        return memcmp(disk, (const void *)address, sizeof(disk)) != 0;
    }
    return 1;
}
#define COV_ENTRY_FOREIGN(address) win_cov_entry_foreign(address)
#include "diagnostics/census/coverage.h"
#define COV_PAGES 2048u
static uintptr_t cov_pages[COV_PAGES];
static DWORD cov_page_old[COV_PAGES];
static unsigned cov_page_count;
static PVOID cov_veh;
/* .text of the running image, from its own section table: the builds' .text sizes differ. */
static const unsigned char *cov_text_image;
static uintptr_t cov_text_lo, cov_text_hi;
static int cov_in_text(uintptr_t address) {
    if (cov_text_image != image) {
        const IMAGE_NT_HEADERS64 *nt =
                (const IMAGE_NT_HEADERS64 *)(X4P(((const IMAGE_DOS_HEADER *)image)->e_lfanew));
        const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
        cov_text_lo = cov_text_hi = 0;
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++) {
            if (!memcmp(sec[i].Name, ".text", 6)) {
                cov_text_lo = (uintptr_t)image + sec[i].VirtualAddress;
                cov_text_hi = cov_text_lo + sec[i].Misc.VirtualSize;
                break;
            }
        }
        cov_text_image = image;
    }
    return address >= cov_text_lo && address < cov_text_hi;
}
static void cov_flush(uintptr_t address) {
    FlushInstructionCache(GetCurrentProcess(), (void *)address, 1);
}
static int cov_page_open(uintptr_t address) {
    const uintptr_t page = address & ~(uintptr_t)0xfff;
    DWORD old;
    for (unsigned i = 0; i < cov_page_count; i++) {
        if (cov_pages[i] == page) {
            return 1;
        }
    }
    if (cov_page_count >= COV_PAGES || !VirtualProtect((void *)page, 0x1000, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    cov_pages[cov_page_count] = page;
    cov_page_old[cov_page_count] = old;
    cov_page_count++;
    return 1;
}
static int cov_pages_close(void) {
    int ok = 1;
    DWORD ignored;
    for (unsigned i = 0; i < cov_page_count; i++) {
        if (!VirtualProtect((void *)cov_pages[i], 0x1000, cov_page_old[i], &ignored)) {
            ok = 0;
        }
    }
    cov_page_count = 0;
    return ok;
}
static LONG CALLBACK cov_vectored(PEXCEPTION_POINTERS e) {
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_BREAKPOINT) {
        const uintptr_t address = (uintptr_t)e->ExceptionRecord->ExceptionAddress;
        if (cov_trap(address)) {
            e->ContextRecord->Rip = address;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static int cov_install_handler(void) {
    if (!cov_veh) {
        cov_veh = AddVectoredExceptionHandler(1, cov_vectored);
    }
    return cov_veh != NULL;
}
/* coverage.txt next to this DLL. */
static int cov_load(void) {
    HMODULE module = NULL;
    WCHAR path[MAX_PATH + 16];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(void *)cov_load, &module)) {
        return 0;
    }
    DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
    if (!n || n >= MAX_PATH) {
        return 0;
    }
    while (n && path[n - 1] != (WCHAR)0x5c && path[n - 1] != L'/') {
        n--; /* 0x5c: backslash */
    }
    static const WCHAR name[] = L"coverage.txt";
    memcpy(path + n, name, sizeof(name));
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                           NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    static char text[COV_MAX * 20];
    DWORD got = 0;
    BOOL ok = ReadFile(f, text, sizeof(text), &got, NULL);
    LARGE_INTEGER size;
    BOOL sized = GetFileSizeEx(f, &size);
    CloseHandle(f);
    return ok && sized && size.QuadPart == (LONGLONG)got && cov_load_text(text, got);
}

/* ---- Modules: watches, ordering, navigation meshes, floating point ---- */

#include "diagnostics/watches/body_watch_win.h" /* hardware write watches on one physics body's position */
#include "diagnostics/watches/health_watch_win.h" /* hardware write watches on one object's hull and shield */
#include "diagnostics/traces/physics_trace.h"
#include "determinism/physics/body_order.h"
#include "determinism/physics/shape_order.h"
#include "determinism/physics/island_order.h" /* island contacts solved in portable order */
#include "determinism/scripts/radar/gravidar_shadow.h" /* the Gravidar pass beside the pathing pass */
#include "determinism/flight/solver_init.h" /* every motion solver starts from zero bytes */
#include "diagnostics/traces/fit_rows.h" /* the Steering flight integration's calls */
#include "diagnostics/traces/fit_trace_win.h"
#include "diagnostics/watches/bank_watch_win.h" /* hardware write watches on a ship's pathing banks */
#include "determinism/physics/contact_orient.h" /* contact pairs' bodies in portable order */
#include "determinism/navigation/nav_octree_sites.h"
#include "determinism/navigation/nav_octree.h"
#include "determinism/navigation/nav_mesh.h"
#include "presentation/render/character_play.h"
#include "presentation/render/anim_load.h" /* an animated part's file loaded before the simulation reads it */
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

static int pcol_overlaps(const void *source, size_t bytes);
static void pcol_unpatch_copy(const void *source, void *copy, size_t bytes); /* players/player_colours.h */
static int fp_patch_overlaps(const void *source, size_t bytes) {
    return osolv_overlaps(source, bytes) || nsolv_overlaps(source, bytes) || xrcp_overlaps(source, bytes) ||
           pcol_overlaps(source, bytes) || pmath_overlaps(source, bytes) || spo_overlaps(source, bytes) ||
           nrw_overlaps(source, bytes) || wai_overlaps(source, bytes) || scw_overlaps(source, bytes) ||
           navs_overlaps(source, bytes) || pdec_overlaps(source, bytes) || pbud_overlaps(source, bytes) ||
           ptf_overlaps(source, bytes) || bpose_overlaps(source, bytes) || stc_overlaps(source, bytes) ||
           fr_len_overlaps(source, bytes) || cov_overlaps(source, bytes) || sinit_overlaps(source, bytes) ||
           ppar_overlaps(source, bytes) || ppass_overlaps(source, bytes) || travel_overlaps(source, bytes) ||
           seta_overlaps(source, bytes) || park_overlaps(source, bytes) || gshadow_overlaps(source, bytes) ||
           gplay_overlaps(source, bytes) || gturn_overlaps(source, bytes) ||
           pvehk_now_overlaps(source, bytes) || fnot_overlaps(source, bytes) || scf_overlaps(source, bytes) ||
           tsig_overlaps(source, bytes) || phyc_overlaps(source, bytes) || rwalk_overlaps(source, bytes) ||
           txf_overlaps(source, bytes);
}
/* Every site the unpatchers put back is in X4's code: a read outside its executable sections needs none.
 * Only the coverage marks keep their own test. An image without section headers (a test's) keeps it all. */
#define FP_VIEW_IMAGE_SPAN 0x6fa9000u
/* [lo, hi): the RVAs of base's executable sections, from its headers; 0 when it has none. */
static int fp_view_exec_span(const unsigned char *base, uint32_t *lo, uint32_t *hi) {
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_SECTION_HEADER sections[96];
    SIZE_T got = 0;
    const HANDLE self = GetCurrentProcess();
    if (!base || !ReadProcessMemory(self, base, &dos, sizeof(dos), &got) || got != sizeof(dos) ||
        dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 || dos.e_lfanew > 0x10000) {
        return 0;
    }
    if (!ReadProcessMemory(self, base + dos.e_lfanew, &nt, sizeof(nt), &got) || got != sizeof(nt) ||
        nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return 0;
    }
    const unsigned count = nt.FileHeader.NumberOfSections;
    if (!count || count > sizeof(sections) / sizeof(*sections)) {
        return 0;
    }
    const unsigned char *first = base + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                                 nt.FileHeader.SizeOfOptionalHeader;
    if (!ReadProcessMemory(self, first, sections, count * sizeof(*sections), &got) ||
        got != count * sizeof(*sections)) {
        return 0;
    }
    uint32_t a = UINT32_MAX, b = 0;
    for (unsigned i = 0; i < count; i++) {
        if (!(sections[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) {
            continue;
        }
        const uint32_t start = sections[i].VirtualAddress, size = sections[i].Misc.VirtualSize
                                                                          ? sections[i].Misc.VirtualSize
                                                                          : sections[i].SizeOfRawData;
        if (start < a) {
            a = start;
        }
        if (start + size > b) {
            b = start + size;
        }
    }
    if (!b || b <= a || b > nt.OptionalHeader.SizeOfImage) {
        return 0;
    }
    *lo = a;
    *hi = b;
    return 1;
}
/* The span is read once per image and published after its bounds. */
static const unsigned char *volatile fp_view_image, *volatile fp_view_lo, *volatile fp_view_hi;
static void fp_view_span(const unsigned char **lo, const unsigned char **hi) {
    const unsigned char *base = image;
    if (base && fp_view_image == base) {
        *lo = fp_view_lo;
        *hi = fp_view_hi;
        return;
    }
    uint32_t a = 0, b = 0;
    if (fp_view_exec_span(base, &a, &b)) {
        *lo = base + a;
        *hi = base + b;
    } else {
        *lo = base;
        *hi = X4P(FP_VIEW_IMAGE_SPAN);
    }
    fp_view_lo = *lo;
    fp_view_hi = *hi;
    MemoryBarrier();
    fp_view_image = base;
}
/* copy holds bytes read at source: every module's patch in place is undone in it. */
static void fp_patch_view(const void *source, void *copy, size_t bytes) {
    if (image) {
        const unsigned char *lo, *hi;
        fp_view_span(&lo, &hi);
        if ((const unsigned char *)source >= hi || (const unsigned char *)source + bytes <= lo) {
            cov_unpatch_copy(source, copy, bytes);
            return;
        }
    }
    osolv_unpatch_copy(source, copy, bytes);
    nsolv_unpatch_copy(source, copy, bytes);
    xrcp_unpatch_copy(source, copy, bytes);
    pcol_unpatch_copy(source, copy, bytes);
    pmath_unpatch_copy(source, copy, bytes);
    spo_unpatch_copy(source, copy, bytes);
    nrw_unpatch_copy(source, copy, bytes);
    wai_unpatch_copy(source, copy, bytes);
    scw_unpatch_copy(source, copy, bytes);
    navs_unpatch_copy(source, copy, bytes);
    pdec_unpatch_copy(source, copy, bytes);
    pbud_unpatch_copy(source, copy, bytes);
    ptf_unpatch_copy(source, copy, bytes);
    bpose_unpatch_copy(source, copy, bytes);
    stc_unpatch_copy(source, copy, bytes);
    fr_len_unpatch_copy(source, copy, bytes);
    cov_unpatch_copy(source, copy, bytes);
    sinit_unpatch_copy(source, copy, bytes);
    ppar_unpatch_copy(source, copy, bytes);
    ppass_unpatch_copy(source, copy, bytes);
    travel_unpatch_copy(source, copy, bytes);
    seta_unpatch_copy(source, copy, bytes);
    park_unpatch_copy(source, copy, bytes);
    gshadow_unpatch_copy(source, copy, bytes);
    gplay_unpatch_copy(source, copy, bytes);
    gturn_unpatch_copy(source, copy, bytes);
    pvehk_now_unpatch_copy(source, copy, bytes);
    fnot_unpatch_copy(source, copy, bytes);
    scf_unpatch_copy(source, copy, bytes);
    tsig_unpatch_copy(source, copy, bytes);
    phyc_unpatch_copy(source, copy, bytes);
    rwalk_unpatch_copy(source, copy, bytes);
    txf_unpatch_copy(source, copy, bytes);
}

/* ---- The relay link's end, and the sites the gate owns ---- */

/* The relay's socket, closed once, with the peer links. */
static void close_connection(void) {
    peer_close();
    SOCKET owned = (SOCKET)InterlockedExchange64((volatile LONG64 *)&connection, (LONG64)INVALID_SOCKET);
    if (owned != INVALID_SOCKET) {
        closesocket(owned);
        WSACleanup();
    }
}
/* Every patched word of the gate and the modules still holds our bytes: checked every gate tick (stop 3). */
static int gate_sites_owned(void) {
    return !(*(uint64_t *)(X4P(WORD_RVA)) != patched_word ||
             (path_installed && *(unsigned __int128 *)(X4P(0xef4610)) != path_patched) || !travel_owned() ||
             !ppar_owned() || !tsnap_owned() || !pilot_owned() ||
             (ship_installed && *(void **)(X4P(SHIP_ENTRY)) != (void *)ship_move) || !ship_ml_owned() ||
             !weapon_owned() || !bullet_owned() || !bullet_cadence_owned() || !speak_timer_owned() ||
             !cr_owned() || !nav_cadence_owned() || !nav_player_owned() || !ss_owned() || !pt_owned() ||
             !wr_owned() || !iorder_owned() || !gshadow_owned() || !gplay_owned() || !gturn_owned() ||
             !corient_owned() || !trr_owned() || !tz_owned() || !gwide_owned() || !view_owned() ||
             !mt_owned() || !rc_owned() || !wfire_owned() || !motion_order_owned() || !wreck_owned() ||
             !ptrace_owned() || !border_owned() || !sorder_owned() || !cplay_owned() || !erng_owned() ||
             !eev_owned() || !brng_owned() || !uic_owned() || !spr_owned() || !ul_owned() || !noct_owned() ||
             !nmesh_owned() || !pmath_owned() || !spo_owned() || !nrw_owned() || !wai_owned() ||
             !scw_owned() || !navs_owned() || !xrcp_owned() || !fpenv_owned() || !pdec_owned() ||
             !pbud_owned() || !ptf_owned() || !bpose_owned() || !sw_owned() || !ll_owned() || !oc_owned() ||
             !po_owned() || !ma_owned() || !br_owned() || !eco_owned() ||
             (attention_installed && *(uint64_t *)(X4P(ATTENTION_ENTRY)) != attention_patched_word) ||
             (mass_installed && *(uint64_t *)(X4P(MASS_ENTRY)) != mass_patched_word) ||
             (death_installed && *(void **)(X4P(DEATH_ENTRY)) != (void *)death_listener) ||
             (death_installed && !death_all_owned()) ||
             (params_installed && *(unsigned __int128 *)(X4P(PARAMS_ENTRY)) != params_patched_word) ||
             (nav_installed && *(void **)(X4P(NAV_ENTRY)) != (void *)nav_move) ||
             (velocity_installed && *(void **)(X4P(VELOCITY_ENTRY)) != (void *)velocity_move) ||
             (shape_installed && *(uint64_t *)(X4P(SHAPE_ENTRY)) != shape_patched_word) ||
             (agent_installed && *(int32_t *)(X4P(AGENT_REL)) != agent_patched_rel) ||
             (ai_installed && *(unsigned __int128 *)(X4P(AI_WORD)) != ai_patched_word) ||
             (radar_installed && *(void **)(X4P(RADAR_ENTRY)) != (void *)radar_handler) ||
             (interrupt_installed && *(uint64_t *)(X4P(INTERRUPT_ENTRY)) != interrupt_patched_word) ||
             (job_rng_installed && *(uint64_t *)(X4P(JOB_QUEUE_ENTRY)) != job_rng_patched_word) ||
             !script_rng_owned() || !md_timed_owned() || !boot_hold_owned() || !md_resume_owned() ||
             !find_order_owned() || !region_rng_owned() || !ai_wait_owned() || !spawn_rng_owned() ||
             !gdl_owned() ||
             (interrupt_step_installed &&
              *(uint64_t *)(X4P(INTERRUPT_STEP_ENTRY)) != interrupt_step_patched_word) ||
             (nested_action_installed &&
              *(unsigned __int128 *)(X4P(NESTED_ACTION_WORD)) != nested_action_patched) ||
             (npc_exec_installed && *(uint64_t *)(X4P(NPC_EXEC_ENTRY)) != npc_exec_patched_word) ||
             (npc_speak_installed && *(uint64_t *)(X4P(NPC_SPEAK_ENTRY)) != npc_speak_patched_word) ||
             (npc_enqueue_installed && *(uint64_t *)(X4P(NPC_ENQUEUE_ENTRY)) != npc_enqueue_patched_word) ||
             (npc_finish_installed && *(uint64_t *)(X4P(NPC_FINISH_ENTRY)) != npc_finish_patched_word) ||
             (npc_ready_installed && *(unsigned __int128 *)(X4P(NPC_READY_WORD)) != npc_ready_patched) ||
             (npc_deadline_installed &&
              *(unsigned __int128 *)(X4P(NPC_DEADLINE_WORD)) != npc_deadline_patched) ||
             (world_identity_installed &&
              *(uint64_t *)(X4P(WORLD_IDENTITY_ENTRY)) != world_identity_patched_word) ||
             (created_installed && *(uint64_t *)(X4P(CREATED_ENTRY)) != created_patched_word) ||
             (rid_installed && *(uint64_t *)(X4P(RID_REMOVE_ENTRY)) != rid_patched_word) ||
             (interrupt_event_installed &&
              *(void **)(X4P(INTERRUPT_EVENT_ENTRY)) != (void *)interrupt_event) ||
             (damage_installed && *(uint64_t *)(X4P(DAMAGE_ENTRY)) != damage_patched_word) ||
             (contact_installed && *(uint64_t *)(X4P(CONTACT_ENTRY)) != contact_patched_word) ||
             (contact_properties_installed &&
              *(uint64_t *)(X4P(CONTACT_PROPERTIES_ENTRY)) != contact_properties_patched_word) ||
             (gravidar_installed && *(uint64_t *)(X4P(GRAVIDAR_WORD)) != gravidar_patched_word) ||
             (gravidar_unit_installed && *(void **)(X4P(GRAVIDAR_UNIT_ENTRY)) != (void *)gravidar_unit) ||
             (flight_installed && *(void **)(X4P(FLIGHT_ENTRY)) != (void *)flight_update) ||
             !seta_speed_ok() ||
             (flight_ctor_installed && *(uint64_t *)(X4P(FLIGHT_CTOR)) != flight_ctor_patched_word) ||
             (event_order_installed && *(uint64_t *)(X4P(EVENT_ORDER_SITE)) != event_order_patched_word) ||
             *(unsigned short *)(X4P(0xfa3302)) != 0x9066 || *(double *)(X4P(0x6adfc60)) != gate_tick_dt() ||
             *(unsigned char *)(X4P(0x6adfc58)));
}
/* Which term of gate_sites_owned failed first (stop reason 3 diagnostics); NULL: all owned. */
static const char *gate_sites_unowned(void) {
    if (*(uint64_t *)(X4P(WORD_RVA)) != patched_word) {
        return "*(uint64_t*)(image+WORD_RVA)!=patched_word";
    }
    if ((path_installed && *(unsigned __int128 *)(X4P(0xef4610)) != path_patched)) {
        return "(path_installed && *(unsigned __int128*)(image+0xef4610)!=path_patched)";
    }
    if (!travel_owned()) {
        return "!travel_owned()";
    }
    if (!ppar_owned()) {
        return "!ppar_owned()";
    }
    if (!tsnap_owned()) {
        return "!tsnap_owned()";
    }
    if (!pilot_owned()) {
        return "!pilot_owned()";
    }
    if ((ship_installed && *(void **)(X4P(SHIP_ENTRY)) != (void *)ship_move)) {
        return "(ship_installed && *(void**)(image+SHIP_ENTRY)!=(void*)ship_move)";
    }
    if (!ship_ml_owned()) {
        return "!ship_ml_owned()";
    }
    if (!weapon_owned()) {
        return "!weapon_owned()";
    }
    if (!bullet_owned()) {
        return "!bullet_owned()";
    }
    if (!bullet_cadence_owned()) {
        return "!bullet_cadence_owned()";
    }
    if (!speak_timer_owned()) {
        return "!speak_timer_owned()";
    }
    if (!cr_owned()) {
        return "!cr_owned()";
    }
    if (!nav_cadence_owned()) {
        return "!nav_cadence_owned()";
    }
    if (!nav_player_owned()) {
        return "!nav_player_owned()";
    }
    if (!ss_owned()) {
        return "!ss_owned()";
    }
    if (!pt_owned()) {
        return "!pt_owned()";
    }
    if (!wr_owned()) {
        return "!wr_owned()";
    }
    if (!iorder_owned()) {
        return "!iorder_owned()";
    }
    if (!gshadow_owned()) {
        return "!gshadow_owned()";
    }
    if (!gplay_owned()) {
        return "!gplay_owned()";
    }
    if (!gturn_owned()) {
        return "!gturn_owned()";
    }
    if (!sinit_owned()) {
        return "!sinit_owned()";
    }
    if (!corient_owned()) {
        return "!corient_owned()";
    }
    if (!trr_owned()) {
        return "!trr_owned()";
    }
    if (!tz_owned()) {
        return "!tz_owned()";
    }
    if (!gwide_owned()) {
        return "!gwide_owned()";
    }
    if (!view_owned()) {
        return "!view_owned()";
    }
    if (!mt_owned()) {
        return "!mt_owned()";
    }
    if (!rc_owned()) {
        return "!rc_owned()";
    }
    if (!wfire_owned()) {
        return "!wfire_owned()";
    }
    if (!motion_order_owned()) {
        return "!motion_order_owned()";
    }
    if (!wreck_owned()) {
        return "!wreck_owned()";
    }
    if (!ptrace_owned()) {
        return "!ptrace_owned()";
    }
    if (!border_owned()) {
        return "!border_owned()";
    }
    if (!sorder_owned()) {
        return "!sorder_owned()";
    }
    if (!erng_owned()) {
        return "!erng_owned()";
    }
    if (!eev_owned()) {
        return "!eev_owned()";
    }
    if (!brng_owned()) {
        return "!brng_owned()";
    }
    if (!uic_owned()) {
        return "!uic_owned()";
    }
    if (!spr_owned()) {
        return "!spr_owned()";
    }
    if (!ul_owned()) {
        return "!ul_owned()";
    }
    if (!noct_owned()) {
        return "!noct_owned()";
    }
    if (!pmath_owned()) {
        return "!pmath_owned()";
    }
    if (!spo_owned()) {
        return "!spo_owned()";
    }
    if (!nrw_owned()) {
        return "!nrw_owned()";
    }
    if (!wai_owned()) {
        return "!wai_owned()";
    }
    if (!scw_owned()) {
        return "!scw_owned()";
    }
    if (!navs_owned()) {
        return "!navs_owned()";
    }
    if (!xrcp_owned()) {
        return "!xrcp_owned()";
    }
    if (!fpenv_owned()) {
        return "!fpenv_owned()";
    }
    if (!pdec_owned()) {
        return "!pdec_owned()";
    }
    if (!pbud_owned()) {
        return "!pbud_owned()";
    }
    if (!ptf_owned()) {
        return "!ptf_owned()";
    }
    if (!bpose_owned()) {
        return "!bpose_owned()";
    }
    if (!sw_owned()) {
        return "!sw_owned()";
    }
    if (!ll_owned()) {
        return "!ll_owned()";
    }
    if (!oc_owned()) {
        return "!oc_owned()";
    }
    if (!po_owned()) {
        return "!po_owned()";
    }
    if (!ma_owned()) {
        return "!ma_owned()";
    }
    if (!br_owned()) {
        return "!br_owned()";
    }
    if (!eco_owned()) {
        return "!eco_owned()";
    }
    if ((attention_installed && *(uint64_t *)(X4P(ATTENTION_ENTRY)) != attention_patched_word)) {
        return "(attention_installed && *(uint64_t*)(image+ATTENTION_ENTRY)!=attention_patched_word)";
    }
    if ((mass_installed && *(uint64_t *)(X4P(MASS_ENTRY)) != mass_patched_word)) {
        return "(mass_installed && *(uint64_t*)(image+MASS_ENTRY)!=mass_patched_word)";
    }
    if ((death_installed && *(void **)(X4P(DEATH_ENTRY)) != (void *)death_listener)) {
        return "(death_installed && *(void**)(image+DEATH_ENTRY)!=(void*)death_listener)";
    }
    if ((death_installed && !death_all_owned())) {
        return "(death_installed && !death_all_owned())";
    }
    if ((params_installed && *(unsigned __int128 *)(X4P(PARAMS_ENTRY)) != params_patched_word)) {
        return "(params_installed && *(unsigned __int128*)(image+PARAMS_ENTRY)!=params_patched_word)";
    }
    if ((nav_installed && *(void **)(X4P(NAV_ENTRY)) != (void *)nav_move)) {
        return "(nav_installed && *(void**)(image+NAV_ENTRY)!=(void*)nav_move)";
    }
    if ((velocity_installed && *(void **)(X4P(VELOCITY_ENTRY)) != (void *)velocity_move)) {
        return "(velocity_installed && *(void**)(image+VELOCITY_ENTRY)!=(void*)velocity_move)";
    }
    if ((shape_installed && *(uint64_t *)(X4P(SHAPE_ENTRY)) != shape_patched_word)) {
        return "(shape_installed && *(uint64_t*)(image+SHAPE_ENTRY)!=shape_patched_word)";
    }
    if ((agent_installed && *(int32_t *)(X4P(AGENT_REL)) != agent_patched_rel)) {
        return "(agent_installed && *(int32_t*)(image+AGENT_REL)!=agent_patched_rel)";
    }
    if ((ai_installed && *(unsigned __int128 *)(X4P(AI_WORD)) != ai_patched_word)) {
        return "(ai_installed && *(unsigned __int128*)(image+AI_WORD)!=ai_patched_word)";
    }
    if ((radar_installed && *(void **)(X4P(RADAR_ENTRY)) != (void *)radar_handler)) {
        return "(radar_installed && *(void**)(image+RADAR_ENTRY)!=(void*)radar_handler)";
    }
    if ((interrupt_installed && *(uint64_t *)(X4P(INTERRUPT_ENTRY)) != interrupt_patched_word)) {
        return "(interrupt_installed && *(uint64_t*)(image+INTERRUPT_ENTRY)!=interrupt_patched_word)";
    }
    if ((job_rng_installed && *(uint64_t *)(X4P(JOB_QUEUE_ENTRY)) != job_rng_patched_word)) {
        return "(job_rng_installed && *(uint64_t*)(image+JOB_QUEUE_ENTRY)!=job_rng_patched_word)";
    }
    if (!script_rng_owned()) {
        return "!script_rng_owned()";
    }
    if (!md_timed_owned()) {
        return "!md_timed_owned()";
    }
    if (!boot_hold_owned()) {
        return "!boot_hold_owned()";
    }
    if (!md_resume_owned()) {
        return "!md_resume_owned()";
    }
    if (!find_order_owned()) {
        return "!find_order_owned()";
    }
    if (!region_rng_owned()) {
        return "!region_rng_owned()";
    }
    if (!ai_wait_owned()) {
        return "!ai_wait_owned()";
    }
    if (!spawn_rng_owned()) {
        return "!spawn_rng_owned()";
    }
    if (!gdl_owned()) {
        return "!gdl_owned()";
    }
    if ((interrupt_step_installed &&
         *(uint64_t *)(X4P(INTERRUPT_STEP_ENTRY)) != interrupt_step_patched_word)) {
        return "(interrupt_step_installed && *(uint64_t*)(image+INTERRUPT_STEP_ENTRY)!=interrupt_step_patc";
    }
    if ((nested_action_installed &&
         *(unsigned __int128 *)(X4P(NESTED_ACTION_WORD)) != nested_action_patched)) {
        return "(nested_action_installed && *(unsigned __int128*)(image+NESTED_ACTION_WORD)!=nested_action";
    }
    if ((npc_exec_installed && *(uint64_t *)(X4P(NPC_EXEC_ENTRY)) != npc_exec_patched_word)) {
        return "(npc_exec_installed && *(uint64_t*)(image+NPC_EXEC_ENTRY)!=npc_exec_patched_word)";
    }
    if ((npc_speak_installed && *(uint64_t *)(X4P(NPC_SPEAK_ENTRY)) != npc_speak_patched_word)) {
        return "(npc_speak_installed && *(uint64_t*)(image+NPC_SPEAK_ENTRY)!=npc_speak_patched_word)";
    }
    if ((npc_enqueue_installed && *(uint64_t *)(X4P(NPC_ENQUEUE_ENTRY)) != npc_enqueue_patched_word)) {
        return "(npc_enqueue_installed && *(uint64_t*)(image+NPC_ENQUEUE_ENTRY)!=npc_enqueue_patched_word)";
    }
    if ((npc_finish_installed && *(uint64_t *)(X4P(NPC_FINISH_ENTRY)) != npc_finish_patched_word)) {
        return "(npc_finish_installed && *(uint64_t*)(image+NPC_FINISH_ENTRY)!=npc_finish_patched_word)";
    }
    if ((npc_ready_installed && *(unsigned __int128 *)(X4P(NPC_READY_WORD)) != npc_ready_patched)) {
        return "(npc_ready_installed && *(unsigned __int128*)(image+NPC_READY_WORD)!=npc_ready_patched)";
    }
    if ((npc_deadline_installed && *(unsigned __int128 *)(X4P(NPC_DEADLINE_WORD)) != npc_deadline_patched)) {
        return "(npc_deadline_installed && *(unsigned __int128*)(image+NPC_DEADLINE_WORD)!=npc_deadline_pa";
    }
    if ((world_identity_installed &&
         *(uint64_t *)(X4P(WORLD_IDENTITY_ENTRY)) != world_identity_patched_word)) {
        return "(world_identity_installed && *(uint64_t*)(image+WORLD_IDENTITY_ENTRY)!=world_identity_patc";
    }
    if ((created_installed && *(uint64_t *)(X4P(CREATED_ENTRY)) != created_patched_word)) {
        return "(created_installed && *(uint64_t*)(image+CREATED_ENTRY)!=created_patched_word)";
    }
    if ((rid_installed && *(uint64_t *)(X4P(RID_REMOVE_ENTRY)) != rid_patched_word)) {
        return "(rid_installed && *(uint64_t*)(image+RID_REMOVE_ENTRY)!=rid_patched_word)";
    }
    if ((interrupt_event_installed && *(void **)(X4P(INTERRUPT_EVENT_ENTRY)) != (void *)interrupt_event)) {
        return "(interrupt_event_installed && *(void**)(image+INTERRUPT_EVENT_ENTRY)!=(void*)interrupt_eve";
    }
    if ((damage_installed && *(uint64_t *)(X4P(DAMAGE_ENTRY)) != damage_patched_word)) {
        return "(damage_installed && *(uint64_t*)(image+DAMAGE_ENTRY)!=damage_patched_word)";
    }
    if ((contact_installed && *(uint64_t *)(X4P(CONTACT_ENTRY)) != contact_patched_word)) {
        return "(contact_installed && *(uint64_t*)(image+CONTACT_ENTRY)!=contact_patched_word)";
    }
    if ((contact_properties_installed &&
         *(uint64_t *)(X4P(CONTACT_PROPERTIES_ENTRY)) != contact_properties_patched_word)) {
        return "(contact_properties_installed && *(uint64_t*)(image+CONTACT_PROPERTIES_ENTRY)!=contact_pro";
    }
    if ((gravidar_installed && *(uint64_t *)(X4P(GRAVIDAR_WORD)) != gravidar_patched_word)) {
        return "(gravidar_installed && *(uint64_t*)(image+GRAVIDAR_WORD)!=gravidar_patched_word)";
    }
    if ((gravidar_unit_installed && *(void **)(X4P(GRAVIDAR_UNIT_ENTRY)) != (void *)gravidar_unit)) {
        return "(gravidar_unit_installed && *(void**)(image+GRAVIDAR_UNIT_ENTRY)!=(void*)gravidar_unit)";
    }
    if ((flight_installed && *(void **)(X4P(FLIGHT_ENTRY)) != (void *)flight_update)) {
        return "(flight_installed && *(void**)(image+FLIGHT_ENTRY)!=(void*)flight_update)";
    }
    if (!seta_speed_ok()) {
        return "!seta_speed_ok()"; /* 1.0, or what session/seta.h wrote */
    }
    if ((flight_ctor_installed && *(uint64_t *)(X4P(FLIGHT_CTOR)) != flight_ctor_patched_word)) {
        return "(flight_ctor_installed && *(uint64_t*)(image+FLIGHT_CTOR)!=flight_ctor_patched_word)";
    }
    if ((event_order_installed && *(uint64_t *)(X4P(EVENT_ORDER_SITE)) != event_order_patched_word)) {
        return "(event_order_installed && *(uint64_t*)(image+EVENT_ORDER_SITE)!=event_order_patched_word)";
    }
    if (*(unsigned short *)(X4P(0xfa3302)) != 0x9066) {
        return "*(unsigned short*)(image+0xfa3302)!=0x9066";
    }
    if (*(double *)(X4P(0x6adfc60)) != gate_tick_dt()) {
        return "*(double*)(image+0x6adfc60)!=gate_tick_dt()";
    }
    if (*(unsigned char *)(X4P(0x6adfc58))) {
        return "*(unsigned char*)(image+0x6adfc58)";
    }
    return NULL;
}
static const char *gate_unowned_detail; /* recorded at stop reason 3 */

/* ---- The stop ---- */

#include "diagnostics/traces/getup_diagnostic_transport.h"
static void join_jobinit_restore(void); /* session/join/join.h: a version 13 joiner's JobEngine::Init call */
static void join_bootev_restore(void); /* session/join/join.h: a version 13 joiner's boot event passes */
static void join_rule_restore(void);
static void join_pcf_restore(void);
static void join_rprt_restore(void); /* session/join/join.h: JOIN_WATCHPCF's call sites (diagnostic) */
static void join_fmt_restore(void); /* session/join/join_precise.h: the full-precision join save */
static void join_parse_restore(void);
static void join_sref_restore(void); /* session/join/join_sref.h: the <ref> writers' and readers' calls */
static void join_ids_restore(void); /* session/join/join_ids.h */
#include "session/leave.h" /* X4 ends the game: the gate stops first, the relay hears it */
/* X4's bytes back, module by module in a fixed order; stats.restored is 0 when any did not come back.
 * With the portable wire or the GetUp transport a second stop returns at once: the first owns the restore. */
static void finish(unsigned reason) {
    leave_tell(reason); /* first: the connection and the active flag are still there */
    cov_unmark(); /* first: every coverage mark and page back before any other restore changes a page */
    timer_resolution_restore();
    chome_restore();
    sprof_restore(); /* reads only: the sampler ends before anything is restored under it */
    world_record_join(); /* the census record being written (reads the gate's own capture tables only) */
    int transport_owned = portable_wire_enabled || gd_enabled;
    AcquireSRWLockExclusive(&portable_wire_lock);
    if (transport_owned && portable_wire_finish_started) {
        ReleaseSRWLockExclusive(&portable_wire_lock);
        return;
    }
    if (!transport_owned || stats.active || !stats.reason) {
        stats.reason = reason;
    }
    if (transport_owned) {
        /* Before inactive is published: no suspended continuation passes before this stop owns restoring. */
        AcquireSRWLockExclusive(&portable_wire_restore_lock);
        portable_wire_finish_started = 1;
        ++portable_wire_epoch;
        InterlockedExchange(&portable_wire_restore_complete, 0);
    }
    rotation_native_stop();
    pgetup_stop(&getup_ledger);
    registry_creation_stop(); /* Additive evidence admission closes before native active clears. */
    created_stop(); /* No created identity is recorded once STOP has begun. */
    creation_rng_stop(); /* Close admission under the same lock as the first RNG write. */
    world_position_rng_restore(); /* Seed admission closes before active clears. */
    InterlockedExchange((volatile LONG *)&stats.active, 0);
    rf_restore(); /* render-only frames: the slot table, the pass holds and the dt word before all else */
    rmid_restore(); /* midstep frames: no new one; the main loop's wait site back */
    if (!park_restore()) {
        stats.restored = 0; /* a parked host draws again */
    }
    uif_restore(); /* the UI in the extra frames: nothing new; a pass in progress ends in its __finally */
    rdisp_restore(); /* display transforms: nothing new; an open slot 10 call restores in its __finally */
    rradar_restore();
    rahead_restore();
    rshot_restore();
    rfoot_restore(); /* the radar camera, the bullets and the people on foot likewise */
    fpred_restore(); /* the own walk's prediction: nothing drawn any more */
    render_rng_restore();
    camera_perturb_restore();
    camoff_restore();
    camfol_restore();
    view_restore();
    mt_restore();
    rc_restore();
    wfire_restore();
    erng_restore();
    eev_restore();
    brng_restore();
    hwp_uninstall();
    dks_uninstall();
    ptrv_uninstall();
    sbody_uninstall();
    gsw_uninstall();
    tast_uninstall();
    tboot_uninstall();
    hudw_uninstall();
    pbomb_uninstall();
    animc_uninstall();
    pcov_uninstall();
    uic_restore();
    spr_restore();
    ul_restore();
    fitw_restore();
    bw_restore();
    bdw_restore();
    hlw_restore();
    ux_restore();
    udv_restore();
    spo_restore();
    nrw_restore();
    wai_restore();
    scw_restore();
    navs_restore();
    pmath_restore();
    xrcp_restore();
    fpenv_restore();
    pdec_restore();
    pbud_restore();
    scf_restore();
    tsig_restore();
    phyc_restore();
    rwalk_restore();
    txf_restore();
    wlay_restore();
    ptf_restore();
    bpose_restore();
    nsolv_restore();
    osolv_restore();
    sw_restore();
    ll_restore();
    oc_restore();
    po_restore();
    ma_restore();
    br_restore();
    eco_restore();
    motion_order_restore();
    wreck_restore();
    st_restore();
    fr_restore();
    ptrace_restore();
    border_restore();
    sorder_restore();
    cplay_restore();
    animld_uninstall();
    prng_uninstall();
    noct_restore();
    nmesh_restore(); /* opens the builds first: a build waiting in a stub runs as natively */
    nos_restore();
    ReleaseSRWLockExclusive(&portable_wire_lock);
    InterlockedExchange(&world_trace_enabled, 0);
    rotation_native_restore();
    origin_restore();
    transition_restore();
    hitn_restore(); /* the call site goes back before the claims' slot ships are released */
    pfire_restore(); /* triggers still ours are cleared */
    patk_restore(); /* the attacked-event decision back to X4's */
    fnot_restore(); /* the faction notices' questions and posts back to X4's */
    pilot_restore(); /* Before the shared request entry's observer restore. */
    request_restore();
    solver_restore();
    world_safe_position_stop();
    world_position_restore();
    world_find_restore();
    world_values_restore();
    world_action_restore();
    world_wait_restore();
    ai_wait_restore(); /* after world_wait_restore: the entry is shared */
    world_queue_restore();
    player_observer_restore();
    creation_restore();
    spawn_rng_restore(); /* the Generate entry word; the creation trace never owns it at the same time */
    registry_origin_close();
    registry_md_restore();
    world_identity_restore();
    job_rng_restore();
    script_rng_restore();
    md_timed_restore();
    boot_hold_restore();
    md_resume_restore();
    find_order_restore();
    region_rng_restore();
    gdl_restore(); /* the U::Sector slot */
    interrupt_restore();
    contact_restore();
    damage_restore();
    gravidar_restore();
    gpost_restore();
    gwide_restore();
    join_jobinit_restore();
    join_bootev_restore();
    join_pcf_restore();
    join_rprt_restore();
    join_rule_restore();
    join_fmt_restore();
    join_parse_restore();
    join_sref_restore();
    join_ids_restore();
    attention_restore();
    mass_restore();
    death_restore();
    spl_restore();
    mfs_restore(); /* its sites first: its owner hook sits in md media's action */
    mdv_restore();
    mdp_restore();
    scl_stop();
    scm_stop();
    mdm_restore();
    speak_timer_restore();
    cr_restore();
    bullet_cadence_restore(); /* the code site first, then the Move wrapper that counts for it */
    bullet_restore();
    shape_restore();
    velocity_restore();
    ss_restore();
    sopen_restore();
    mrng_restore();
    uih_restore();
    vev_restore();
    mspec_restore();
    hown_restore();
    fpcb_restore();
    ffig_restore();
    laud_restore();
    hzc_restore(); /* before the timer whose wrapper calls it */
    seta_restore(); /* its sites, and a speed it wrote back to normal */
    pt_restore();
    wr_restore();
    iorder_restore();
    sinit_restore();
    corient_restore();
    trr_restore();
    tzl_restore(); /* before the zone order: its entries hold no state */
    tz_restore();
    dw_stop();
    nav_player_restore(); /* the player controller entry first: it counts through the cadence */
    nav_cadence_restore(); /* the code sites first, then the Move wrapper that counts for them */
    nav_restore();
    params_restore();
    weapon_restore();
    ship_restore();
    spline_restore();
    agent_restore();
    radar_restore();
    ai_restore();
    flight_restore();
    if (path_installed) {
        path_restored = swap_path(path_patched, path_original);
        if (path_restored) {
            path_installed = 0;
        }
    }
    if (installed) {
        stats.restored = swap_word(patched_word, original_word);
        if (stats.restored) {
            installed = 0;
        }
    }
    path_det_restore();
    if (path_det_budget_applied) {
        stats.restored = 0;
    }
    pstamp_restore();
    ppass_restore();
    if (ppass_installed) {
        stats.restored = 0;
    }
    ppar_restore();
    if (ppar_installed) {
        stats.restored = 0;
    }
    travel_restore();
    if (travel_installed) {
        stats.restored = 0;
    }
    tsnap_restore();
    if (tsnap_installed) {
        stats.restored = 0;
    }
    ai_sched_restore();
    event_rng_stop();
    event_order_restore();
    if (event_order_installed) {
        stats.restored = 0;
    }
    created_restore();
    if (created_installed) {
        stats.restored = 0;
    }
    rid_restore();
    if (rid_installed) {
        stats.restored = 0;
    }
    if (render_rng_installed) {
        stats.restored = 0;
    }
    if (bullet_cadence_installed) {
        stats.restored = 0;
    }
    if (speak_timer_installed) {
        stats.restored = 0;
    }
    if (cr_patched) {
        stats.restored = 0;
    }
    if (nav_cadence_installed) {
        stats.restored = 0;
    }
    if (nav_player_installed) {
        stats.restored = 0;
    }
    if (ss_installed) {
        stats.restored = 0;
    }
    if (pt_installed) {
        stats.restored = 0;
    }
    if (wr_installed) {
        stats.restored = 0;
    }
    if (trr_installed) {
        stats.restored = 0;
    }
    if (tz_installed) {
        stats.restored = 0;
    }
    if (tzl_installed) {
        stats.restored = 0;
    }
    if (gwide_armed && !gwide_restored) {
        stats.restored = 0;
    }
    if (gshadow_installed) {
        stats.restored = 0;
    }
    if (view_installed) {
        stats.restored = 0;
    }
    if (st_installed || st_chain_installed) {
        stats.restored = 0;
    }
    if (ptf_installed) {
        stats.restored = 0;
    }
    if (bpose_installed || osolv_installed || nsolv_installed) {
        stats.restored = 0;
    }
    if (fr_installed) {
        stats.restored = 0;
    }
    if (rmid_installed) {
        stats.restored = 0;
    }
    if (mt_installed) {
        stats.restored = 0;
    }
    if (rc_installed) {
        stats.restored = 0;
    }
    if (wfire_installed) {
        stats.restored = 0;
    }
    if (erng_installed) {
        stats.restored = 0;
    }
    if (eev_installed) {
        stats.restored = 0;
    }
    if (patk_installed) {
        stats.restored = 0;
    }
    if (brng_installed) {
        stats.restored = 0;
    }
    if (hwp_installed) {
        stats.restored = 0;
    }
    if (dks_installed) {
        stats.restored = 0;
    }
    if (ptrv_installed) {
        stats.restored = 0;
    }
    if (sbody_installed) {
        stats.restored = 0;
    }
    if (gsw_installed) {
        stats.restored = 0;
    }
    if (tast_installed) {
        stats.restored = 0;
    }
    if (hudw_installed) {
        stats.restored = 0;
    }
    if (pbomb_installed) {
        stats.restored = 0;
    }
    if (animc_installed) {
        stats.restored = 0;
    }
    if (animld_installed) {
        stats.restored = 0;
    }
    if (prng_installed) {
        stats.restored = 0;
    }
    if (pcov_installed) {
        stats.restored = 0;
    }
    if (uic_installed) {
        stats.restored = 0;
    }
    if (spr_installed) {
        stats.restored = 0;
    }
    if (ul_installed) {
        stats.restored = 0;
    }
    if (pmath_installed) {
        stats.restored = 0;
    }
    if (xrcp_installed) {
        stats.restored = 0;
    }
    if (fpenv_installed) {
        stats.restored = 0;
    }
    if (pdec_installed) {
        stats.restored = 0;
    }
    if (sw_installed) {
        stats.restored = 0;
    }
    if (ll_installed) {
        stats.restored = 0;
    }
    if (oc_installed) {
        stats.restored = 0;
    }
    if (po_installed) {
        stats.restored = 0;
    }
    if (ma_installed) {
        stats.restored = 0;
    }
    if (br_installed) {
        stats.restored = 0;
    }
    if (eco_installed) {
        stats.restored = 0;
    }
    if (motion_order_installed) {
        stats.restored = 0;
    }
    if (ptrace_installed || border_installed || sorder_installed || noct_installed || nmesh_installed ||
        cplay_installed) {
        stats.restored = 0;
    }
    if (registry_md_owned && !registry_md_restored) {
        stats.restored = 0;
    }
    if (pilot_armed && !pilot_restored) {
        stats.restored = 0;
    }
    if (pres_armed && !pres_restored) {
        stats.restored = 0;
    }
    if (uirep_armed && !uirep_restored) {
        stats.restored = 0;
    }
    if (uiguard_armed && !uiguard_restored) {
        stats.restored = 0;
    }
    if (hitn_installed) {
        stats.restored = 0;
    }
    if (script_rng_armed && !script_rng_restored) {
        stats.restored = 0;
    }
    if ((md_timed_armed && !md_timed_restored) || (boot_hold_armed && !boot_hold_restored)) {
        stats.restored = 0;
    }
    if (md_resume_armed && !md_resume_restored) {
        stats.restored = 0;
    }
    if (find_order_armed && !find_order_restored) {
        stats.restored = 0;
    }
    if (region_rng_armed && !region_rng_restored) {
        stats.restored = 0;
    }
    if (gdl_armed && !gdl_restored) {
        stats.restored = 0;
    }
    if (spawn_rng_armed && !spawn_rng_restored) {
        stats.restored = 0;
    }
    if (ai_wait_armed && !ai_wait_restored) {
        stats.restored = 0;
    }
    if (speech_time_armed && npc_deadline_installed) {
        stats.restored = 0; /* interrupt_restore owns the shared deadline word */
    }
    if (creation_owned || creation_restore_failures || creation_rng_active || creation_rng_restore_failures) {
        stats.restored = 0;
    }
    if (!rotation_native_restored()) {
        stats.restored = 0;
    }
    restore_dt();
    if (!portable_wire_draining && !(gd_enabled && boot_phase == 3)) {
        close_connection();
    }
    if (transport_owned) {
        InterlockedExchange(&portable_wire_restore_complete, 1);
        ReleaseSRWLockExclusive(&portable_wire_restore_lock);
    }
}

/* ---- The frame: X4's FrameTick and the pathing pass's release ---- */

static void dclk_main_restore(void); /* presentation/render/display_clock.h */
/* X4's FrameTick, once: for an admitted step and for every frame the gate does not hold. */
static void gate_original_once(tick_fn original, void *frame, unsigned char loading) {
    rmid_draw_due(1); /* FrameTick flips the lists: a midstep picture still waiting is drawn first */
    sclock_frame(); /* speech_clock.h: the unpaused clock's start, right before tick 1's frame */
    if (gd_enabled && boot_phase == 3) {
        gd_original(original, frame, loading);
        return;
    }
    int counted = portable_native_configured && boot_phase == 3, claimed = 0;
    if (counted && portable_wire_enabled) {
        /* Claimed against a stop without a lock held across FrameTick: its Lua callbacks may stop the gate.
         * A later stop may overlap a claimed FrameTick; an earlier one finishes its restore first. */
        AcquireSRWLockExclusive(&portable_wire_lock);
        if (stats.active && !portable_wire_finish_started) {
            InterlockedIncrement64(&portable_native_calls);
            claimed = 1;
        }
        ReleaseSRWLockExclusive(&portable_wire_lock);
        if (!claimed) {
            AcquireSRWLockShared(&portable_wire_restore_lock);
            if (!InterlockedCompareExchange(&portable_wire_restore_complete, 0, 0)) {
                portable_wire_stage = "restoration_not_published";
                InterlockedIncrement64(&portable_native_failures);
            }
            ReleaseSRWLockShared(&portable_wire_restore_lock);
        }
    }
    if (counted && !claimed) {
        InterlockedIncrement64(&portable_native_calls);
    }
    swatch_mark(SWATCH_FRAME, loading); /* diagnostics/watches/step_watch.h: X4's frame has the main thread */
    original(frame, loading);
    dclk_main_restore(); /* the display clock's main-thread time and render delta back after the draw */
    swatch_mark(SWATCH_GATE, loading);
    if (counted) {
        InterlockedIncrement64(&portable_native_returns);
    }
}
static uint64_t path_boot_passes[3]; /* passes released natively in boot phases 0-2 (loading frames) */
/* X4's release of the pathing pass (native_gate_serial_pathing): the step's pre-pass work, the release, then
 * the pass waited for before the universe and AI updates can race its reads. The one completion token taken
 * is put back for X4's own join. */
static BOOL WINAPI path_release(HANDLE semaphore, LONG count, LPLONG previous) {
    /* Worker layout: while the pathing thread waits for this wake; a refusal stops the first step. */
    if (InterlockedCompareExchange(&wlay_pending, 0, 0)) {
        wlay_apply(*(unsigned char **)(X4P(0x6cf21c8)));
    }
    if (boot_mode && boot_phase < 3) {
        ++path_boot_passes[boot_phase >= 0 && boot_phase < 3 ? boot_phase : 0];
        return ReleaseSemaphore(semaphore, count, previous);
    }
    if (boot_mode) {
        accept_ui();
    }
    /* A render-only frame (presentation/render/render_frames.h): no pass and none of the step's work. */
    if (InterlockedCompareExchange(&rf_frame_open, 0, 0)) {
        return rf_path_release(semaphore, count, previous);
    }
    unsigned char *manager = *(unsigned char **)(X4P(0x6cf21c8));
    int valid = stats.active && GetCurrentThreadId() == ui_thread && manager && count == 1 &&
                previous == NULL && semaphore == *(HANDLE *)(manager + 0x18) &&
                *(int *)(manager + 0x84) == 2 && manager[0x88] == 0;
    LARGE_INTEGER join_entered = {0}, join_released = {0}, join_joined = {0},
                  join_left = {0}; /* travel_join_timing (measurement) */
    LARGE_INTEGER pre_at[TRAVEL_PRE_PARTS + 1];
    memset(pre_at, 0, sizeof(pre_at)); /* travel_pre_timing: where the pre-release work goes */
    if (valid) {
        gate_sim_begin();
        join_entered = gate_sim_started;
        pre_at[0] = join_entered;
    }
    if (valid && wlay_armed && !wlay_check()) {
        finish(WLAY_STOP_REASON);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    if (valid && !snapshot_prepare()) {
        InterlockedIncrement64(&snapshot_failures);
        finish(74);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    if (valid && !world_trace_boundary(WT_PATH_BEFORE)) {
        InterlockedIncrement64(&world_trace_early_failures);
        finish(74);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    QueryPerformanceCounter(&pre_at[1]);
    if (valid && ai_sched_armed && !ai_sched_frame()) {
        InterlockedIncrement64(&ai_sched_failures);
        finish(84);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    QueryPerformanceCounter(&pre_at[2]);
    gravidar_publish_fn publish = (ai_sched_mask & AI_SCHED_ORDER)
                                          ? ai_sched_publish
                                          : (gravidar_publish_fn)(X4P(GRAVIDAR_PUBLISH));
    if (gwide_mode == GWIDE_MODE_SORT) {
        gwide_inner = publish;
        publish = gwide_publish;
    } /* census-zone: zone groups in portable order for the pass */
    /* native_gate_gravidar_overlap: 'early' publishes here, 'pass' right before the release. */
    if (valid && gravidar_pending && !gravidar_join(*(void **)(X4P(0x6cf1650)), STEP_WAIT_MS(1000))) {
        InterlockedIncrement64(&gravidar_failures);
        finish(62);
    }
    const LONG grav_mode = valid && gravidar_installed ? InterlockedCompareExchange(&gravidar_overlap, 0, 0)
                                                       : GRAVIDAR_OVERLAP_OFF;
    const int grav_overlap = grav_mode != GRAVIDAR_OVERLAP_OFF;
    if (valid && gravidar_installed && !GRAVIDAR_OVERLAP_AT_PASS(grav_mode) &&
        !(grav_overlap ? gravidar_kick(publish, *(void **)(X4P(0x6cf1650)), STEP_WAIT_MS(1000))
                       : gravidar_frame(publish, *(void **)(X4P(0x6cf1650)), STEP_WAIT_MS(1000)))) {
        InterlockedIncrement64(&gravidar_failures);
        finish(62);
    }
    QueryPerformanceCounter(&pre_at[3]);
    /* The pass is joined: put the Gravidar zone groups, then the sector list, back into address order. */
    if (!grav_overlap && valid && stats.active && gwide_permuted && !gwide_settle()) {
        finish(GWIDE_STOP_REASON);
    }
    if (!grav_overlap && valid && stats.active && ai_sched_armed && !ai_sched_settle()) {
        InterlockedIncrement64(&ai_sched_failures);
        finish(84);
    }
    QueryPerformanceCounter(&pre_at[4]);
    if (valid && (path_det_mask & PATH_DET_BUDGET_BIT) && !path_det_budget_frame(manager)) {
        InterlockedIncrement64(&path_det_failures);
        finish(79);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    if (valid && InterlockedCompareExchange(&tsnap_active, 0, 0) && !tsnap_before_release(manager)) {
        InterlockedIncrement64(&tsnap_failures);
        finish(89);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    if (valid && stats.active && pilot_armed && !pilot_before_release()) {
        InterlockedIncrement64(&pilot_failures);
        finish(pilot_stop_reason());
        return ReleaseSemaphore(semaphore, count, previous);
    }
    /* Pilot firing: this tick's triggers, after the pilot frame table, before slot 3. */
    if (valid && stats.active && pfire_armed && !pfire_before_release()) {
        InterlockedIncrement64(&pfire_failures);
        finish(PFIRE_STOP_REASON);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    /* Cutscene ready on the game clock (determinism/attention/cutscene_ready.h). */
    if (valid && stats.active && cr_armed && !cr_before_release()) {
        finish(CR_STOP_REASON);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    /* Virtual players: the canonical player block after the previous frame, before the pass. */
    if (valid && stats.active && vpl_armed && !vpl_pass(stats.issued)) {
        finish(VPS_STOP_REASON);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    if (valid && stats.active) {
        co_before_release();
    }
    QueryPerformanceCounter(&pre_at[5]);
    /* Tempzone order: RunPass's slot clear, then the slot parked for the pass. */
    if (valid && stats.active && !tz_before_release()) {
        InterlockedIncrement64(&tz_failures);
        finish(TZ_STOP_REASON);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    QueryPerformanceCounter(&pre_at[6]);
    /* SPLINE_PHASE (determinism/flight/spline_phase.h): the routes requested since the last join, before the
     * pass. */
    /* native_gate_gravidar_first: the publish of the next block, before this drain. */
    const int grav_first =
            InterlockedCompareExchange(&gravidar_first, 0, 0) && GRAVIDAR_OVERLAP_AT_PASS(grav_mode);
    if (valid && stats.active && grav_first &&
        !gravidar_pass_kick(grav_mode, publish, *(void **)(X4P(0x6cf1650)), STEP_WAIT_MS(1000))) {
        InterlockedIncrement64(&gravidar_failures);
        finish(62);
    }
    if (valid && stats.active && !scw_phase_drain(0)) {
        gravidar_hold_end();
        finish(SCW_STOP_REASON);
        return ReleaseSemaphore(semaphore, count, previous);
    }
    /* 'pass': the Gravidar publish after every pre-release module: it runs beside the pathing pass alone. */
    if (valid && stats.active && !grav_first && GRAVIDAR_OVERLAP_AT_PASS(grav_mode) &&
        !gravidar_pass_kick(grav_mode, publish, *(void **)(X4P(0x6cf1650)), STEP_WAIT_MS(1000))) {
        InterlockedIncrement64(&gravidar_failures);
        finish(62);
    }
    pstamp_before_release(); /* determinism/navigation/path_stamp.h */
    if (valid && (path_options & 1)) {
        InterlockedExchange(&path_pass_open, 1);
    }
    QueryPerformanceCounter(&join_released);
    pre_at[TRAVEL_PRE_PARTS] = join_released;
    BOOL result = ReleaseSemaphore(semaphore, count, previous);
    if (!valid || !result) {
        gravidar_hold_end();
        InterlockedExchange(&path_pass_open, 0);
        finish(22);
        return result;
    }
    if (path_options & 2) {
        void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
        if (!slots || !slots[0]) {
            gravidar_hold_end();
            finish(25);
            return result;
        }
        /* Test only: the MoveWorker's thread RNG word per admitted frame, no other thread's. */
        uint64_t seed = lockstep_seed(0x4e41544956454741ULL, stats.issued, 0, 0, 0, 0);
        *(uint64_t *)((unsigned char *)slots[0] + 0x318) = seed;
        ++rng_seeds;
        dw_frame_begin((uint64_t *)((unsigned char *)slots[0] + 0x318));
    }
    if (!(path_options & 1)) {
        gravidar_hold_end();
        return result;
    }
    HANDLE done = *(HANDLE *)(manager + 0x10);
    DWORD waited = pstamp_wait(manager, X4P(PATH_DET_NAV_VTABLE), done,
                               STEP_WAIT_MS(5000)); /* the stamps' list is made in the wait */
    QueryPerformanceCounter(&join_joined);
    gravidar_hold_end(); /* 'after' (determinism/scripts/radar/gravidar.h): the Gravidar pass starts now */
    if (waited != WAIT_OBJECT_0) {
        finish(23);
        return result;
    }
    LONG prior = -1;
    if (!ReleaseSemaphore(done, 1, &prior) || prior != 0) {
        finish(24);
        return result;
    }
    ++path_joins;
    InterlockedExchange(&path_pass_open, 0);
    if ((path_det_mask & PATH_DET_REFRESH_BIT) && stats.active) {
        pstamp_joined(manager, X4P(PATH_DET_NAV_VTABLE)); /* the plain stamps, beside the radar pass */
    }
    /* The overlapped Gravidar pass, before anything else of the frame: then its settles. */
    if (gravidar_pending || (grav_mode == GRAVIDAR_OVERLAP_BEFORE && stats.active)) {
        if (!gravidar_join(*(void **)(X4P(0x6cf1650)), STEP_WAIT_MS(1000))) {
            InterlockedIncrement64(&gravidar_failures);
            finish(62);
        }
        if (stats.active && gwide_permuted && !gwide_settle()) {
            finish(GWIDE_STOP_REASON);
        }
        if (stats.active && ai_sched_armed && !ai_sched_settle()) {
            InterlockedIncrement64(&ai_sched_failures);
            finish(84);
        }
        QueryPerformanceCounter(&join_joined);
    }
    LARGE_INTEGER post_at[TRAVEL_POST_PARTS + 1];
    post_at[0] = join_joined; /* travel_post_timing: where the post work goes */
    /* Before anything flushes events: wait for late batch command-list splices. */
    if (InterlockedCompareExchange(&tsnap_active, 0, 0) && stats.active && !tsnap_after_join(manager)) {
        InterlockedIncrement64(&tsnap_failures);
        finish(89);
    }
    QueryPerformanceCounter(&post_at[1]);
    if (!world_trace_boundary(WT_PATH_AFTER)) {
        InterlockedIncrement64(&world_trace_early_failures);
        finish(74);
    }
    QueryPerformanceCounter(&post_at[2]);
    /* Late splices drained: the parked slot back and at most one tempzone grant, before the stamping. */
    if (stats.active && !tz_after_join()) {
        InterlockedIncrement64(&tz_failures);
        finish(TZ_STOP_REASON);
    }
    QueryPerformanceCounter(&post_at[3]);
    /* The pass is joined; its batch lists stay unchanged until the next release. */
    if ((path_det_mask & PATH_DET_REFRESH_BIT) && stats.active && !pstamp_frame(manager)) {
        InterlockedIncrement64(&path_det_failures);
        finish(79);
    }
    QueryPerformanceCounter(&post_at[4]);
    /* After the stamping: its refreshes post transition and waypoint events too. */
    if (stats.active) {
        co_after_join(InterlockedCompareExchange(&tsnap_active, 0, 0) != 0);
    }
    QueryPerformanceCounter(&post_at[5]);
    /* SPLINE_PHASE: the routes the pass's spline updates requested, while nothing else moves the world. */
    if (stats.active && !scw_phase_drain(1)) {
        finish(SCW_STOP_REASON);
    }
    QueryPerformanceCounter(&join_left);
    post_at[TRAVEL_POST_PARTS] = join_left;
    travel_post_timing(post_at);
    travel_join_timing((uint64_t)join_entered.QuadPart, (uint64_t)join_released.QuadPart,
                       (uint64_t)join_joined.QuadPart, (uint64_t)join_left.QuadPart);
    travel_pre_timing(pre_at);
    /* A midstep frame (render_midstep.h): after the join, before slot 3, nothing else running. */
    rmid_after_join();
    uif_step_note(); /* presentation/ui/ui_frames.h: slot 3 (the step's own map update) starts now */
    return result;
}

/* ---- Closing the window while the gate waits ---- */

/* A close waiting in the queue while the gate holds the main thread: the waits stop (6), X4 closes as ever.
 * WM_QUIT, WM_CLOSE, the taskbar's Close, a click on the close button, Alt+F4; peeked, never removed. */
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

/* ---- Modules: the display clock and its watches ---- */

#include "diagnostics/watches/map_watch.h" /* diagnostic: the map and the player camera, one row a step */
#include "presentation/render/display_clock.h" /* the display clock for named draws */
#include "diagnostics/watches/fx_clock.h" /* diagnostic: the clocks and effects of each drawn frame */

/* ---- The step ---- */

/* An admitted step from the permit on: the pace hold, FrameTick with dt = 1/hz, the timing. */
static void gate_step(tick_fn original, void *frame, unsigned char loading, LARGE_INTEGER ft_begin) {
    LARGE_INTEGER ft_permit, ft_end;
    QueryPerformanceCounter(&ft_permit);
    ft_wait = ft_us(ft_begin, ft_permit);
    /* Paced to real time after the report left; a hot joiner catching up runs unpaced. */
    if (stats.active) {
        if (join_catching_up()) {
            gate_pace.origin = 0;
        } else {
            gate_pace_wait();
        }
    }
    /* A rate entry for this step switches now: after the old rate's last hold, before any read of it. */
    if (stats.active && trate_armed) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        unsigned reason = trate_step(stats.issued, f.QuadPart);
        if (reason) {
            finish(reason);
            gate_original_once(original, frame, loading);
            return;
        }
        trate_count();
        if (trate_test_due(stats.issued)) { /* native_gate_tick_test_load: busy time on the main thread */
            LARGE_INTEGER a, b;
            QueryPerformanceCounter(&a);
            do {
                YieldProcessor();
                QueryPerformanceCounter(&b);
            } while ((b.QuadPart - a.QuadPart) * 1000 < (int64_t)trate_test_ms * f.QuadPart);
            ++trate_test_steps;
        }
    }
    QueryPerformanceCounter(&ft_permit);
    itime_start(); /* players/input/input_times.h */
    if (rf_fps) {
        rf_last_start = ft_permit.QuadPart;
    }
    rmid_step_begin(ft_permit.QuadPart);
    if (stats.active && trate_armed && !join_catching_up()) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        trate_load_note(ft_permit.QuadPart, f.QuadPart, gate_pace_us + ft_wait + rmid_last_mid_us);
        char load[176];
        int n = trate_load_report(load, sizeof(load), ft_permit.QuadPart, f.QuadPart, secret, stats.slot,
                                  stats.issued, gate_rate_frame_us());
        if (n > 0) {
            gate_wire_send(load, (size_t)n);
        }
    }
    gsw_tick(); /* gate_sweep.h: crossings no step touched, handed to X4 at the step's start */
    InterlockedExchange64(&scw_frame_qpc, ft_permit.QuadPart);
    InterlockedExchange(&scw_frame_open, 1); /* determinism/flight/spline_phase.h */
    if (stats.active) {
        seta_step(stats.issued); /* the speed of this step, before its FrameTick (session/seta.h) */
    }
    if (stats.active) {
        park_step(stats.issued, rf_fps || rmid_armed); /* a parked host: this step's picture or none */
    }
    gate_original_once(original, frame, loading);
    rmid_present_mark(RMID_PRESENT_STEP);
    InterlockedExchange(&scw_frame_open, 0);
    QueryPerformanceCounter(&ft_end);
    ft_frame = ft_us(ft_permit, ft_end);
    ft_sum_wait += ft_wait;
    ft_sum_frame += ft_frame;
    ++ft_frames;
    ft_last_end = (uint64_t)ft_end.QuadPart;
}

/* ---- Modules: protocol 5, hot join, periodic saves ---- */

/* Protocol 5 (opt-in): the relay chooses the window; the plan's pilot delay is adopted before tick 1. */
#define ADAPT_WITH_PILOT 1
#include "core/net/adaptive.h"
#include "session/join/join.h" /* hot join: join save, side table and gate state */
#include "session/periodic_save.h" /* every client saves at the same tick boundaries */
#include "players/factions/research_owner.h" /* research per faction: a finished module credits its owner */
#include "session/join/join_passes.h" /* hot join: the joiner's pass of T at its admission */
#include "session/join/join_specdrop.h" /* hot join: the load's one-shot view cache specifications */
#include "session/join/join_pctl.h" /* hot join: X4's own PlayerController's values at T */

/* ---- Hot join's answers for earlier modules ---- */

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

/* ---- The frame hook ---- */

/* One main-thread frame: the checks, the boot's phases, the completed step's work, the report, the wait
 * for the permit, then the step. Any failure stops the gate, and X4's frame runs once without it. */
static void gate_tick_body(void *frame, unsigned char loading) {
    tick_fn original = (tick_fn)(X4P(TICK_RVA));
    if (!stats.active) {
        gate_original_once(original, frame, loading);
        return;
    }
    if (leave_due()) {
        finish(LEAVE_STOP_REASON);
        gate_original_once(original, frame, loading);
        return;
    } /* X4 ends the game: before anything touches its world */
    LARGE_INTEGER ft_entry, ft_mark;
    QueryPerformanceCounter(&ft_entry);
    chome_tick(); /* core/cpu_home.h */
    /* Measurement only (native_gate_overhead_off): the modules' per-tick checks on every Nth tick. */
    const int checks_due =
            gate_check_stride == 1 || (gate_check_stride && stats.issued % gate_check_stride == 0);
    ++gate_check_calls;
    if (checks_due) {
        if (radar_installed && radar_failures) {
            finish(60);
            gate_original_once(original, frame, loading);
            return;
        }
        if (gravidar_installed && gravidar_failures) {
            finish(62);
            gate_original_once(original, frame, loading);
            return;
        }
        if (gravidar_key_failures || gravidar_time_failures) {
            finish(83);
            gate_original_once(original, frame, loading);
            return;
        }
        if ((interrupt_installed || interrupt_event_installed) && interrupt_failures) {
            finish(68);
            gate_original_once(original, frame, loading);
            return;
        }
        if (job_rng_installed && job_rng_failures) {
            finish(81);
            gate_original_once(original, frame, loading);
            return;
        }
        if (script_rng_armed && script_rng_failures) {
            finish(82);
            gate_original_once(original, frame, loading);
            return;
        }
        if ((md_timed_armed && md_timed_failures) || (boot_hold_armed && boot_hold_failures)) {
            finish(86);
            gate_original_once(original, frame, loading);
            return;
        }
        if (md_resume_armed && md_resume_failures) {
            finish(87);
            gate_original_once(original, frame, loading);
            return;
        }
        if (find_order_armed && find_order_failures) {
            finish(92);
            gate_original_once(original, frame, loading);
            return;
        }
        if (region_rng_armed && region_rng_failures) {
            finish(93);
            gate_original_once(original, frame, loading);
            return;
        }
        if (gdl_armed && gdl_failures) {
            finish(GDL_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (spawn_rng_armed && spawn_rng_failures) {
            finish(SPAWN_RNG_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ai_wait_armed && ai_wait_failures) {
            finish(88);
            gate_original_once(original, frame, loading);
            return;
        }
        if (speech_time_armed && speech_time_failures) {
            finish(SPEECH_TIME_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (damage_installed && damage_failures) {
            finish(66);
            gate_original_once(original, frame, loading);
            return;
        }
        if (contact_installed && contact_failures) {
            finish(70);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ai_seeded && ai_failures) {
            finish(30);
            gate_original_once(original, frame, loading);
            return;
        }
        if (agent_seeded && agent_failures) {
            finish(32);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ship_seeded && ship_failures) {
            finish(34);
            gate_original_once(original, frame, loading);
            return;
        }
        if (weapon_seeded && weapon_failures) {
            finish(38);
            gate_original_once(original, frame, loading);
            return;
        }
        if (params_installed && params_trace_failures) {
            finish(40);
            gate_original_once(original, frame, loading);
            return;
        }
        if (nav_installed && nav_failures) {
            finish(42);
            gate_original_once(original, frame, loading);
            return;
        }
        if (velocity_installed && velocity_failures) {
            finish(44);
            gate_original_once(original, frame, loading);
            return;
        }
        if (shape_installed && shape_failures) {
            finish(46);
            gate_original_once(original, frame, loading);
            return;
        }
        if (bullet_installed && bullet_failures) {
            finish(48);
            gate_original_once(original, frame, loading);
            return;
        }
        if (death_installed && death_failures) {
            finish(50);
            gate_original_once(original, frame, loading);
            return;
        }
        if (mass_installed && mass_failures) {
            finish(52);
            gate_original_once(original, frame, loading);
            return;
        }
        if (attention_installed && attention_failures) {
            finish(54);
            gate_original_once(original, frame, loading);
            return;
        }
        if (flight_installed && flight_failures) {
            finish(55);
            gate_original_once(original, frame, loading);
            return;
        }
        if (spline_installed && spline_failures) {
            finish(58);
            gate_original_once(original, frame, loading);
            return;
        }
        if (path_det_mask && path_det_failures) {
            finish(79);
            gate_original_once(original, frame, loading);
            return;
        }
        if (travel_installed && travel_failures) {
            finish(85);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ppar_installed && !ppar_check()) {
            finish(PPAR_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (tsnap_installed && tsnap_failures) {
            finish(89);
            gate_original_once(original, frame, loading);
            return;
        }
        if (pilot_armed && pilot_failures) {
            if (!pslot_stop_deferred()) {
                finish(pilot_stop_reason());
            }
            gate_original_once(original, frame, loading);
            return;
        }
        if (event_order_armed && event_order_failures) {
            finish(80);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ai_sched_armed && ai_sched_failures) {
            finish(84);
            gate_original_once(original, frame, loading);
            return;
        }
        if (render_rng_installed && !render_rng_check()) {
            finish(90);
            gate_original_once(original, frame, loading);
            return;
        }
        if (bullet_cadence_installed && !bullet_cadence_check()) {
            finish(94);
            gate_original_once(original, frame, loading);
            return;
        }
        if (speak_timer_installed && !speak_timer_check()) {
            finish(SPEAK_TIMER_STOP);
            gate_original_once(original, frame, loading);
            return;
        }
        if (sclock_armed && !sclock_tick()) {
            finish(SCLOCK_STOP);
            gate_original_once(original, frame, loading);
            return;
        }
        if (nav_cadence_installed && !nav_cadence_check()) {
            finish(95);
            gate_original_once(original, frame, loading);
            return;
        }
        if (nav_player_installed && !nav_player_check()) {
            finish(95);
            gate_original_once(original, frame, loading);
            return;
        }
        if (co_armed && !co_check()) {
            finish(CO_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ss_installed && !ss_check()) {
            finish(SS_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if ((dw_armed || dw_frame_armed) && !dw_check()) {
            finish(DW_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (pt_installed && !pt_check()) {
            finish(PT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (hzc_installed && !hzc_check()) {
            finish(HZC_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (seta_armed && !seta_check()) {
            finish(SETA_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (park_armed && !park_check()) {
            finish(PARK_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (wr_installed && !wr_check()) {
            finish(WR_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (iorder_installed && !iorder_check()) {
            finish(IORDER_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (sinit_armed && !sinit_check()) {
            finish(SINIT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (mspec_installed && !mspec_intact()) {
            finish(MSPEC_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (laud_installed && !laud_check()) {
            finish(LAUD_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        laud_frame(); /* this client's own slot 2..N: its space music when it changed */
        if (fpcb_installed && !fpcb_intact()) {
            finish(FPCB_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (hown_installed && !hown_intact()) {
            finish(HOWN_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (hown_installed && GetCurrentThreadId() == ui_thread) {
            hown_sweep(); /* another slot's head off this client's camera (presentation/render/head_own.h) */
        }
        if (corient_installed && !corient_check()) {
            finish(CORIENT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (psnd_installed() && !psnd_check()) {
            finish(PSND_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (psctx_armed_any() && !psctx_check()) {
            finish(PSCTX_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ptran_installed && !ptran_check()) {
            finish(PTRAN_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (trr_installed && !trr_check()) {
            finish(TRR_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (tz_installed && (check_turn(CHECK_TURN_TZ) || tz_failures) && !tz_check()) {
            finish(TZ_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (gwide_active && !gwide_check()) {
            finish(GWIDE_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (view_installed && (check_turn(CHECK_TURN_VIEW) || view_failures) && !view_check()) {
            finish(97);
            gate_original_once(original, frame, loading);
            return;
        }
        if (hyb_armed && !hyb_check()) {
            finish(HYB_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (camoff_applied && !camoff_check()) {
            finish(98);
            gate_original_once(original, frame, loading);
            return;
        }
        if (camfol_applied && !camfol_check()) {
            finish(CAMFOL_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (mt_installed && (check_turn(CHECK_TURN_MT) || mt_failures) && !mt_check()) {
            finish(MT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (rc_installed && (check_turn(CHECK_TURN_RC) || rc_failures) && !rc_check()) {
            finish(rc_stop_reason());
            gate_original_once(original, frame, loading);
            return;
        }
        if (wfire_installed && !wfire_check()) {
            finish(WFIRE_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (erng_installed && !erng_check()) {
            finish(ERNG_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (brng_installed && !brng_check()) {
            finish(BRNG_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (hwp_installed && !hwp_check()) {
            finish(HWP_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (dks_installed && !dks_check()) {
            finish(DKS_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ptrv_installed && !ptrv_check()) {
            finish(PTRV_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (sbody_installed && !sbody_check()) {
            finish(SBODY_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (gsw_installed && !gsw_check()) {
            finish(GSW_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (tast_installed && !tast_check()) {
            finish(TAST_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (tboot_installed && !tboot_check()) {
            finish(TBOOT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (hudw_installed && !hudw_check()) {
            finish(HUDW_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (pbomb_installed && !pbomb_check()) {
            finish(PBOMB_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (animc_installed && !animc_check()) {
            finish(ANIMC_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (pcov_installed && !pcov_check()) {
            finish(PCOV_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (uic_installed && !uic_check()) {
            finish(UIC_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (spr_installed && !spr_check()) {
            finish(SPR_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ul_installed && !ul_check()) {
            finish(UL_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ux_installed && !ux_check()) {
            finish(UX_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (udv_installed && !udv_check()) {
            finish(UDV_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
    }
    bw_tick();
    if (checks_due) {
        if (pmath_installed && !pmath_check()) {
            finish(PMATH_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (spo_installed && !spo_check()) {
            finish(SPO_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (nrw_installed && !nrw_check()) {
            finish(NRW_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (wai_installed && !wai_check()) {
            finish(WAI_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (scw_installed && !scw_check()) {
            finish(SCW_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (navs_installed && !navs_check()) {
            finish(NAVS_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (xrcp_installed && (check_turn(CHECK_TURN_XRCP) || xrcp_failures) && !xrcp_check()) {
            finish(XRCP_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (fpenv_installed && !fpenv_tick(stats.issued)) {
            finish(FPENV_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (pdec_installed && !pdec_check()) {
            finish(PDEC_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (pbud_installed && !pbud_check()) {
            finish(PBUD_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        scf_check(); /* no stop: a changed entry only ends the flags' use (failures=) */
        phyc_check(); /* determinism/physics/physics_calls.h */
        tsig_check(); /* no stop either: nothing simulated depends on these calls */
        rwalk_check(); /* nor here: whoever walks, the radar finds the same */
        txf_check(); /* nor here: the picture alone */
        if (ptf_installed && !ptf_check()) {
            finish(PTF_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (bpose_installed && !bpose_check()) {
            finish(BPOSE_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (sw_installed && !sw_check()) {
            finish(SW_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ll_installed && !ll_check()) {
            finish(LL_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (oc_installed && (check_turn(CHECK_TURN_OC) || oc_failures) && !oc_check()) {
            finish(OC_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (po_installed && !po_check()) {
            finish(PO_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ma_installed && !ma_check()) {
            finish(MA_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (eco_installed && !eco_check()) {
            finish(ECO_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (fr_installed && !fr_check()) {
            finish(FR_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (event_rng_armed &&
            !event_rng_check(event_order_installed && event_order_armed && !event_order_failures)) {
            finish(EVENT_RNG_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ptrace_installed && !ptrace_check()) {
            finish(PTRACE_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (border_installed && !border_check()) {
            finish(BORDER_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (sorder_installed && (check_turn(CHECK_TURN_SORDER) || sorder_failures || sorder_cur.pending) &&
            !sorder_check()) {
            finish(SORDER_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (cplay_installed && !cplay_check()) {
            finish(CPLAY_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (cplay_installed) {
            cplay_keep_frame(stats.issued); /* native_gate_character_keep: loaded assets kept resident */
        }
        /* native_gate_area_jobs_defer: the area jobs due now posted, in request order. */
        if ((areaj_defer_on || areaj_in_flight()) && !areaj_release(stats.issued, AREAJ_JOIN_MS)) {
            finish(AREAJ_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (animld_installed && !animld_check()) {
            finish(ANIMLD_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (prng_installed && !prng_check()) {
            finish(PRNG_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (noct_installed && (check_turn(CHECK_TURN_NOCT) || noct_failures) && !noct_check()) {
            finish(NOCT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (nmesh_installed && (check_turn(CHECK_TURN_NMESH) || nmesh_failures) && !nmesh_check()) {
            finish(NMESH_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!predict_check_live()) {
            finish(PREDICT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!rdisp_check()) {
            finish(RDISP_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!rradar_check()) {
            finish(RRADAR_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!rshot_check()) {
            finish(RSHOT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!rfoot_check()) {
            finish(RFOOT_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!rmid_tick_check()) {
            finish(RMID_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!opred_check_live()) {
            finish(OPRED_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!hitn_check()) {
            finish(HITN_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!pfire_check()) {
            finish(PFIRE_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!patk_check()) {
            finish(PATK_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
    }
    DWORD thread = GetCurrentThreadId();
    if (!main_thread) {
        main_thread = thread;
    }
    void *table = *(void **)(X4P(TABLE_RVA));
    if (registry_md_installed && (registry_md_failures || registry_origin_failures || creation_failures)) {
        finish(75);
        gate_original_once(original, frame, loading);
        return;
    }
    if (world_identity_installed && world_identity_failures) {
        finish(72);
        gate_original_once(original, frame, loading);
        return;
    }
    if (created_armed && created_failures) {
        finish(CREATED_STOP_REASON);
        gate_original_once(original, frame, loading);
        return;
    }
    if (origin_failed() || getup_failed()) {
        finish(74);
        gate_original_once(original, frame, loading);
        return;
    }
    if (snapshot_configured &&
        (snapshot_failures || (stats.issued >= join_tick_base() + 4 && snapshot_enrolled != 12))) {
        finish(74);
        gate_original_once(original, frame, loading);
        return;
    }
    if (boot_mode && boot_phase < 3) {
        join_boot_frame(); /* hot join: the joiner's job engine stays off until its admission */
        ULONGLONG boot_timeout = boot_limit_ms();
        if (thread != main_thread || GetTickCount64() - boot_started > boot_timeout) {
            finish(26);
            gate_original_once(original, frame, loading);
            return;
        }
        boot_phase = boot_next(boot_phase, loading || (table && *(int *)((unsigned char *)table + 0x130)));
        if (boot_phase < 3) {
            /* Zero the idle Gravidar round-robin cursor before the load pass. */
            if (ai_sched_armed && !ai_sched_boot(boot_phase)) {
                InterlockedIncrement64(&ai_sched_failures);
                finish(84);
            }
            gate_original_once(original, frame, loading);
            return;
        }
        if (ai_sched_armed && !ai_sched_release()) {
            InterlockedIncrement64(&ai_sched_failures);
            finish(84);
            gate_original_once(original, frame, loading);
            return;
        }
        world_identity_seal(); /* Imports are over: lookups go lock-free. */
        /* Later creations get created identities; with native_gate_created_load the load's too, here. */
        if (!created_begin()) {
            finish(CREATED_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (!rid_seal()) {
            finish(RID_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        if (gravidar_time_sync && !gravidar_boot_drain()) {
            InterlockedIncrement64(&gravidar_time_failures);
            finish(83);
            gate_original_once(original, frame, loading);
            return;
        }
        if (ai_sched_armed && !ai_sched_admit()) {
            InterlockedIncrement64(&ai_sched_failures);
            finish(84);
            gate_original_once(original, frame, loading);
            return;
        }
        if (boot_hold_armed && !boot_hold_admit()) {
            InterlockedIncrement64(&boot_hold_failures);
            finish(86);
            gate_original_once(original, frame, loading);
            return;
        }
        /* Gravidar idle after the boot drain: active units back to their constructor times. */
        if (gdl_armed && !gdl_admit()) {
            InterlockedIncrement64(&gdl_failures);
            finish(GDL_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
        /* Hot join: a joiner's world gets the session's side table and gate state; ticks count on. */
        if (!join_admit()) {
            finish(JOIN_STOP_REASON);
            gate_original_once(original, frame, loading);
            return;
        }
    }
    if (thread != main_thread || loading || !table || *(int *)((unsigned char *)table + 0x130)) {
        finish(2);
        gate_original_once(original, frame, loading);
        return;
    }
    if (!gate_sites_owned()) {
        gate_unowned_detail = gate_sites_unowned();
        finish(3);
        gate_original_once(original, frame, loading);
        return;
    }
    if (snapshot_configured && !snapshot_bound &&
        !snapshot_bind((snapshot_find_fn)(X4P(0xced70)), *(void **)(X4P(0x6cf1500)))) {
        InterlockedIncrement64(&snapshot_failures);
        finish(74);
        gate_original_once(original, frame, loading);
        return;
    }
    if (!world_trace_bind()) {
        InterlockedIncrement64(&world_trace_early_failures);
        finish(74);
        gate_original_once(original, frame, loading);
        return;
    }
    if (!transition_saved_bind()) {
        finish(74);
        gate_original_once(original, frame, loading);
        return;
    }
    if (!origin_bind()) {
        finish(74);
        gate_original_once(original, frame, loading);
        return;
    }
    {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        ft_checks = ft_us(ft_entry, now);
        ft_sum_checks += ft_checks;
    }
    if (rf_gap) {
        /* The frame just run was render-only: the step's own work is done, only its admission is left. */
        unsigned reason = rf_after_frame() ? rf_admit(original, frame, loading, rf_reply, sizeof(rf_reply))
                                           : RF_STOP_REASON;
        if (reason == RF_STARTED) {
            return;
        }
        if (!reason && !rf_close_gap()) {
            reason = RF_STOP_REASON;
        }
        if (reason) {
            finish(reason);
            gate_original_once(original, frame, loading);
            return;
        }
        previous_game = stats.game;
        ++stats.issued;
        rf_step_counted();
        gate_step(original, frame, loading, rf_ft_begin);
        return;
    }
    stats.game = *(double *)(X4P(GAME_RVA));
    stats.real = *(double *)(X4P(REAL_RVA));
    if (stats.issued && !join_skip_dt_once()) {
        double error = fabs((stats.game - previous_game) -
                            gate_step_dt()); /* dt * the step's speed (SETA, session/seta.h) */
        if (error > stats.max_dt_error) {
            stats.max_dt_error = error;
        }
        if (error > 1e-8 || (!portable_wire_enabled && stats.report_tick != stats.issued)) {
            finish(4);
            gate_original_once(original, frame, loading);
            return;
        }
    }
    stats.completed = stats.issued;
    /* The frame just run is complete and its MoveWorker joined: resolve its creations. */
    QueryPerformanceCounter(&ft_mark);
    if (!created_frame(stats.completed)) {
        finish(CREATED_STOP_REASON);
        gate_original_once(original, frame, loading);
        return;
    }
    {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        ft_created = ft_us(ft_mark, now);
        ft_mark = now;
    }
    actor_all_frame(stats.completed); /* fold the frame's all-ship actor RNG tallies */
    /* Mass traffic and region passes: the passes kicked at the end of the frame just run complete here. */
    if (mt_installed && !mt_join(stats.completed, MT_TIMEOUT_MS)) {
        finish(MT_STOP_REASON);
        gate_original_once(original, frame, loading);
        return;
    }
    /* Object nav octrees (native_gate_nav_octree): the frame's builds joined here. */
    if (noct_installed && !noct_join(stats.completed, NOCT_JOIN_MS)) {
        noct_open_builds();
        finish(NOCT_STOP_REASON);
        gate_original_once(original, frame, loading);
        return;
    }
    /* Interior nav helpers (native_gate_nav_mesh): the frame's builds joined here, before the runtime IDs. */
    if (nmesh_installed && !nmesh_join(stats.completed, NMESH_JOIN_MS)) {
        nmesh_open_builds();
        finish(NMESH_STOP_REASON);
        gate_original_once(original, frame, loading);
        return;
    }
    /* Runtime IDs: every thread that allocates in the frame has joined. */
    if (!rid_frame(stats.completed)) {
        finish(RID_STOP_REASON);
        gate_original_once(original, frame, loading);
        return;
    }
    /* The simulation camera's sites, at the first join after its stand-in is set. */
    if (rc_installed && !rc_join_point(stats.completed)) {
        finish(rc_stop_reason());
        gate_original_once(original, frame, loading);
        return;
    }
    /* Hot join: the join save, side table and package after step T, before its report. Never stops. */
    join_boundary(stats.completed);
    psave_boundary(stats.completed); /* periodic save (native_gate_save_every): never stops */
    {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        ft_join = ft_us(ft_mark, now);
        ft_mark = now;
    }
    if (!rotation_native_frame_ready() || !portable_native_capture(stats.completed, frame, loading)) {
        finish(74);
        gate_original_once(original, frame, loading);
        return;
    }
    /* Wire crypto covers the protocol 3/4 relay path only; the portable and GetUp transports are refused. */
    if (wcg.armed && (portable_wire_enabled || gd_enabled)) {
        finish(WCG_STOP_INVALID);
        gate_original_once(original, frame, loading);
        return;
    }
    if (portable_wire_enabled) {
        portable_transport_tick(original, frame, loading);
        return;
    }
    if (gd_enabled) {
        gd_tick(original, frame, loading);
        return;
    }
    pfresh_seal(stats.completed, blob_proposal); /* the step is over, its report not written yet */
    static char packet[GATE_STATE_MAX], reply[GATE_PERMIT_MAX];
    uint64_t gamebits, realbits;
    memcpy(&gamebits, &stats.game, 8);
    memcpy(&realbits, &stats.real, 8);
    int length =
            wire_adaptive
                    ? snprintf(packet, sizeof(packet), "NGSTATE|5|%s|%u|%llu|%016llx|%016llx|%s|%u|%u|%s",
                               secret, stats.slot, (unsigned long long)stats.completed,
                               (unsigned long long)gamebits, (unsigned long long)realbits, digest,
                               wire_clients, adapt_epoch, blob_proposal)
            : wire_lookahead
                    ? snprintf(packet, sizeof(packet), "NGSTATE|4|%s|%u|%llu|%016llx|%016llx|%s|%u|%u|%s",
                               secret, stats.slot, (unsigned long long)stats.completed,
                               (unsigned long long)gamebits, (unsigned long long)realbits, digest,
                               wire_clients, wire_lookahead, blob_proposal)
            : wire_version == 3
                    ? snprintf(packet, sizeof(packet), "NGSTATE|3|%s|%u|%llu|%016llx|%016llx|%s|%u|%s",
                               secret, stats.slot, (unsigned long long)stats.completed,
                               (unsigned long long)gamebits, (unsigned long long)realbits, digest,
                               wire_clients, blob_proposal)
                    : snprintf(packet, sizeof(packet), "NGSTATE|2|%s|%u|%llu|%016llx|%016llx|%s|%s", secret,
                               stats.slot, (unsigned long long)stats.completed, (unsigned long long)gamebits,
                               (unsigned long long)realbits, digest, proposal);
    /* gate.wire_crypto: the first frame runs the handshake; every report then carries its signed inputs. */
    if (wcg.armed && length >= 0 && (size_t)length < sizeof(packet)) {
        unsigned reason = wcg_prepare(packet, &length, sizeof(packet));
        if (reason) {
            finish(reason);
            gate_original_once(original, frame, loading);
            return;
        }
    }
    ULONGLONG start = GetTickCount64(), last = 0;
    LARGE_INTEGER ft_begin;
    QueryPerformanceCounter(&ft_begin);
    if (ft_last_end) {
        LARGE_INTEGER prior;
        prior.QuadPart = (LONGLONG)ft_last_end;
        ft_outside = ft_us(prior, ft_begin);
        ft_sum_outside += ft_outside;
    }
    ft_pre = ft_us(ft_entry, ft_begin);
    ft_sum_pre += ft_pre;
    ft_capture = ft_us(ft_mark, ft_begin);
    ft_sum_capture += ft_capture;
    {
        uint64_t reads = read_local_calls;
        ft_reads = reads - ft_reads_last;
        ft_reads_last = reads;
    }
    if (length < 0 || (size_t)length >= sizeof(packet)) {
        finish(56);
    } else if (wire_lookahead || wire_adaptive) {
        /* Protocols 4 and 5: the next permit is often held already. With native_gate_render_fps the time
         * until the step is due fills with render-only frames. */
        unsigned reason = rf_fps ? rf_boundary(original, frame, loading, packet, (size_t)length, reply,
                                               sizeof(reply), ft_begin)
                          : wire_adaptive ? adapt_frame(packet, (size_t)length, reply, sizeof(reply))
                                          : lookahead_frame(packet, (size_t)length, reply, sizeof(reply));
        if (reason == RF_STARTED) {
            return;
        }
        if (!reason && portable_native_configured) {
            portable_native_stage = "nonzero_permit";
            InterlockedIncrement64(&portable_native_failures);
            reason = 56;
        }
        if (reason) {
            finish(reason);
        } else {
            previous_game = stats.game;
            ++stats.issued;
            rf_step_counted();
        }
    } else {
        for (;;) {
            ULONGLONG now = GetTickCount64();
            double drift = fabs(*(double *)(X4P(GAME_RVA)) - stats.game);
            if (drift > stats.wait_game_delta) {
                stats.wait_game_delta = drift;
            }
            if (drift > 0) {
                finish(5);
                break;
            }
            if (closed_window()) {
                finish(6);
                break;
            }
            if (now - start > timeout_ms) {
                finish(7);
                break;
            }
            if (!last || now - last >= 100) {
                gate_wire_send(packet, (size_t)length);
                last = now;
                ++stats.waits;
            }
            swatch_wait();
            int count = gate_wire_recv(reply, (int)sizeof(reply) - 1);
            swatch_waited();
            if (count < 0) {
                int error = WSAGetLastError();
                if (error != WSAETIMEDOUT && error != WSAEWOULDBLOCK) {
                    finish(8);
                    break;
                }
                continue;
            }
            if (wcg.stop) {
                finish(wcg.stop);
                break;
            }
            reply[count] = 0;
            if ((size_t)count != strlen(reply)) {
                continue;
            }
            char permit[128], stop[128];
            snprintf(permit, sizeof(permit), "NGGO|%u|%s|%u|%llu", wire_version, secret, stats.slot,
                     (unsigned long long)(stats.completed + 1));
            snprintf(stop, sizeof(stop), "NGSTOP|%u|%s|%u|%llu", wire_version, secret, stats.slot,
                     (unsigned long long)stats.completed);
            if (!strcmp(reply, stop)) {
                finish(1);
                break;
            }
            int accepted =
                    wire_version == 3
                            ? gate_permit_blobs(reply, (size_t)count, permit, stats.slot, wire_clients,
                                                join_own(stats.completed, blob_proposal), blob_inputs)
                            : gate_permit_inputs(reply, permit, stats.slot, proposal, inputs[0], inputs[1]);
            if (accepted < 0) {
                finish(56);
                break;
            }
            if (!accepted) {
                continue;
            }
            if (portable_native_configured &&
                (!wire_pair() || strcmp(inputs[0], "00000000") || strcmp(inputs[1], "00000000"))) {
                portable_native_stage = "nonzero_permit";
                InterlockedIncrement64(&portable_native_failures);
                finish(56);
                break;
            }
            previous_game = stats.game;
            ++stats.issued;
            break;
        }
    }
    gate_step(original, frame, loading, ft_begin);
}
/* X4's frame call lands here (the thunk at offset 0); the step watch marks the gate's own time. */
static void gate_tick(void *frame, unsigned char loading) {
    swatch_mark(SWATCH_GATE, loading);
    gate_tick_body(frame, loading);
    swatch_mark(SWATCH_LOOP, loading);
}

/* ---- The thunk page ---- */

#include "x4/thunk_emit.h"
typedef LPVOID(WINAPI *thunk_allocate_fn)(LPVOID, SIZE_T, DWORD, DWORD);
typedef BOOL(WINAPI *thunk_protect_fn)(LPVOID, SIZE_T, DWORD, PDWORD);
typedef BOOL(WINAPI *thunk_flush_fn)(HANDLE, LPCVOID, SIZE_T);
typedef BOOL(WINAPI *thunk_free_fn)(LPVOID, SIZE_T, DWORD);
/* A page within rel32 reach of the frame call, searched outward in 64 KiB steps; read and execute only. */
static unsigned char *make_thunk_using(thunk_allocate_fn allocate, thunk_protect_fn protect,
                                       thunk_flush_fn flush, thunk_free_fn release) {
    uintptr_t at = (uintptr_t)(X4P(CALL_RVA)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    allocate((void *)candidate, THUNK_PAGE_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            DWORD old;
            if (!thunk_prepare_page(p) || !protect(p, THUNK_PAGE_SIZE, PAGE_EXECUTE_READ, &old) ||
                !flush(GetCurrentProcess(), p, THUNK_PAGE_SIZE) || !thunk_page_rx(p)) {
                release(p, 0, MEM_RELEASE);
                return NULL;
            }
            return p;
        }
    }
    return NULL;
}
static unsigned char *make_thunk(void) {
    return make_thunk_using(VirtualAlloc, VirtualProtect, FlushInstructionCache, VirtualFree);
}

/* ---- Start ---- */

/* The serial pathing pass: X4's release call goes through the thunk's pointer at +32 (path_release).
 * options: 1 joins the pass at the gate, 2 seeds the MoveWorker's RNG word (test only). */
static int enable_path_experiment(unsigned options) {
    if (!stats.active || GetCurrentThreadId() != ui_thread ||
        !IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE128)) {
        return 0;
    }
    if (!hash_ok(X4P(0xef4609), 24, "9521924be3f2996ee22a20824955a1792ccacf464894df9c1f7ce1cf90c56103") ||
        !hash_ok(X4P(0xeac170), 123, "8487d9a8922f92b790f68759933ac3011a10746f828a634ffc5fcb68ab24bd36") ||
        !hash_ok(X4P(0xeabf00), 610, "ab33c0bdd8e30609ba6f21c60741387dcec42558efd38d3e7749185ef2d937ce")) {
        return 0;
    }
    /* The gate thunk's permanent page also holds this indirect-call pointer. */
    if (!thunk_slot_ready(32)) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 32) - (intptr_t)(X4P(0xef461a));
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    memcpy(&path_original, X4P(0xef4610), 16);
    path_patched = path_original;
    int32_t relative = (int32_t)distance;
    memcpy((unsigned char *)&path_patched + 6, &relative, 4);
    if (!swap_path(path_original, path_patched)) {
        return 0;
    }
    path_options = options;
    path_installed = 1;
    return 1;
}
/* Check the arguments, verify X4, open the relay socket, make the thunk, patch the frame call: 0, a stop. */
static int start_gate(unsigned slot, unsigned port, const char *token, unsigned timeout,
                      const char *initial_digest, int boot) {
    if (used || slot < 1 || slot > wire_clients || (wire_lookahead && wire_version != 3) ||
        (wcg.armed && wire_version != 3) || !peer_config_ok() || (wire_adaptive && peer_on()) ||
        port < 1024 || port > 65535 || timeout < 1000 || timeout > 300000 || !valid_hex(token, 32) ||
        !valid_hex(initial_digest, 64)) {
        return 10;
    }
    if (!verify()) {
        return 11;
    }
    if (!boot &&
        (*(unsigned short *)(X4P(0xfa3302)) != 0x9066 || *(double *)(X4P(0x6adfc60)) != gate_tick_dt())) {
        return 12;
    }
    void *table = *(void **)(X4P(TABLE_RVA));
    if (!table || (!boot && *(int *)((unsigned char *)table + 0x130))) {
        return 13;
    }
    if (GetModuleHandleW(L"x4lan_hooks_64.dll")) {
        return 14;
    }
    HMODULE pin;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (LPCWSTR)(void *)start_gate, &pin)) {
        return 15;
    }
    if (boot && !install_dt()) {
        return 27;
    }
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) {
        restore_dt();
        return 16;
    }
    connection = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (connection == INVALID_SOCKET) {
        WSACleanup();
        restore_dt();
        return 17;
    }
    struct sockaddr_in remote;
    memset(&remote, 0, sizeof(remote));
    remote.sin_family = AF_INET;
    remote.sin_port = htons((u_short)port);
    remote.sin_addr.s_addr = relay_address ? relay_address : htonl(INADDR_LOOPBACK);
    DWORD receive_timeout = 25;
    if (setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, (const char *)&receive_timeout,
                   sizeof(receive_timeout))) {
        finish(77);
        return 77;
    }
    if (connect(connection, (struct sockaddr *)&remote, sizeof(remote))) {
        finish(18);
        return 18;
    }
    thunk = make_thunk();
    if (!thunk) {
        finish(19);
        return 19;
    }
    memcpy(&original_word, X4P(WORD_RVA), 8);
    patched_word = original_word;
    int32_t rel = (int32_t)(thunk - (X4P(CALL_RVA) + 5));
    memcpy((unsigned char *)&patched_word + 3, &rel, 4);
    memset(&stats, 0, sizeof(stats));
    stats.slot = slot;
    strcpy(secret, token);
    strcpy(digest, initial_digest);
    lookahead_reset();
    adapt_reset();
    strcpy(initial_state_digest, initial_digest);
    remote_port = port;
    ui_thread = GetCurrentThreadId();
    timeout_ms = timeout;
    stats.active = 1;
    used = 1;
    boot_mode = boot;
    boot_started = GetTickCount64();
    if (!swap_word(original_word, patched_word)) {
        finish(20);
        return 20;
    }
    if (InterlockedCompareExchange(&crash_note_armed, 0, 0)) {
        pgone_install(); /* X4 verified: the player-gone guard (with the note) */
    }
    installed = 1;
    return 0;
}

/* ---- The C API, the Lua ABI, gate.start and gate.boot ---- */

#include "core/gate_exports.h"

#include "core/gate_lua_abi.h"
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
#include "core/gate_lua_wire.h"
#include "core/net/lua/adaptive_lua.h"
#include "core/lua/tick_rate_lua.h" /* gate.tick_dynamic, tick_test_load, tick_dynamic_status, tick_now */
/* The probe's option mask (tools/dev/native_gate_probe.lua): one bit per module, a whole number < 2^53. */
static int boot_option_mask_valid(double options) {
    return isfinite(options) && options >= 0 && options <= 9007199254740991.0 && floor(options) == options &&
           !((uint64_t)options & ~(1125899906842623ULL | SOLVER_OPTION | REGISTRY_MD_BIT | REQUEST_OPTION));
}
/* gate.boot(slot, port, token, timeout, digest, options): refuses a bit without the bits it needs, starts
 * once, then installs each option's module in a fixed order. A reloaded UI repeating the arguments gets 0. */
static int lua_boot(lua_State *L) {
    unsigned slot = (unsigned)p_lua_tonumber(L, 1), port = (unsigned)p_lua_tonumber(L, 2);
    const char *token = p_lua_tolstring(L, 3, NULL), *hash = p_lua_tolstring(L, 5, NULL);
    double options = p_lua_tonumber(L, 6);
    /* UI reloads are allowed only for this same process-owned session. */
    int result = 10;
    if (!boot_option_mask_valid(options) ||
        (((uint64_t)options & REQUEST_OPTION) &&
         (!((uint64_t)options & SOLVER_OPTION) || !((uint64_t)options & 896))) ||
        (((uint64_t)options & SOLVER_OPTION) && (!((uint64_t)options & 70368744177664ULL) ||
                                                 !((uint64_t)options & 28) || !((uint64_t)options & 1))) ||
        (((uint64_t)options & 562949953421312ULL) && !((uint64_t)options & 281474976710656ULL)) ||
        (((uint64_t)options & 140737488355328ULL) && !((uint64_t)options & 281474976710656ULL)) ||
        (((uint64_t)options & 281474976710656ULL) &&
         (((uint64_t)options & 72567767433216ULL) != 72567767433216ULL)) ||
        (((uint64_t)options & REGISTRY_MD_BIT) &&
         (!((uint64_t)options & 70368744177664ULL) || !((uint64_t)options & 96) || !((uint64_t)options & 1) ||
          !((uint64_t)options & 2199023255552ULL))) ||
        (((uint64_t)options & 35184372088832ULL) && !((uint64_t)options & 17592186044416ULL)) ||
        (((uint64_t)options & 17592186044416ULL) && (((uint64_t)options & 6291456) != 6291456)) ||
        (((uint64_t)options & 4398046511104ULL) && !((uint64_t)options & 2199023255552ULL)) ||
        (((uint64_t)options & 549755813888ULL) && !((uint64_t)options & 274877906944ULL)) ||
        (((uint64_t)options & 274877906944ULL) && !((uint64_t)options & 137438953472ULL)) ||
        (((uint64_t)options & 137438953472ULL) &&
         (!((uint64_t)options & 68719476736ULL) || !((uint64_t)options & 1))) ||
        (((uint64_t)options & 68719476736ULL) && !((uint64_t)options & 96)) ||
        (((uint64_t)options & 34359738368ULL) &&
         (!((uint64_t)options & 8589934592ULL) || !((uint64_t)options & 512) || !((uint64_t)options & 1))) ||
        (((uint64_t)options & 17179869184ULL) &&
         (!((uint64_t)options & 8589934592ULL) || !((uint64_t)options & 512))) ||
        (((uint64_t)options & 0x80000000ULL) && !((uint64_t)options & 16)) ||
        (((uint64_t)options & 0x100000000ULL) && !((uint64_t)options & 8))) {
        p_lua_pushnumber(L, result);
        return 1;
    }
    if (boot_mode && used && stats.active && slot == stats.slot && port == remote_port &&
        (uint64_t)options == boot_options && valid_hex(token, 32) && !strcmp(secret, token) &&
        valid_hex(hash, 64) && !strcmp(hash, initial_state_digest)) {
        result = 0;
    } else if (!used) {
        result = start_gate(slot, port, token, (unsigned)p_lua_tonumber(L, 4), hash, 1);
        if (!result) {
            boot_options = (uint64_t)options;
            if ((boot_options & 70368744177664ULL) && !world_identity_install()) {
                finish(71);
                result = 71;
            }
            if (!result && (boot_options & 3) && !enable_path_experiment(boot_options & 3)) {
                finish(21);
                result = 21;
            }
            if (!result && (boot_options & 28) &&
                !flight_install((boot_options & 8) != 0, (boot_options & 16) != 0,
                                (boot_options & 0x80000000ULL) != 0, (boot_options & 0x100000000ULL) != 0)) {
                finish(28);
                result = 28;
            }
            if (!result && (boot_options & 96) && !ai_install((boot_options & 64) != 0)) {
                finish(29);
                result = 29;
            }
            if (!result && (boot_options & REGISTRY_MD_BIT) && !registry_md_install()) {
                finish(75);
                result = 75;
            }
            if (!result && (boot_options & 2199023255552ULL) &&
                !interrupt_install((boot_options & 4398046511104ULL) != 0)) {
                finish(67);
                result = 67;
            }
            if (!result && (boot_options & REGISTRY_MD_BIT) && !registry_origin_enable()) {
                finish(75);
                result = 75;
            }
            if (!result && (boot_options & 68719476736ULL) && !radar_install()) {
                finish(59);
                result = 59;
            }
            if (!result && (boot_options & 137438953472ULL) &&
                !gravidar_install((boot_options & 274877906944ULL) != 0,
                                  (boot_options & 549755813888ULL) != 0)) {
                finish(61);
                result = 61;
            }
            if (!result && (boot_options & 1099511627776ULL) && !damage_install()) {
                finish(65);
                result = 65;
            }
            if (!result && (boot_options & 8796093022208ULL) && !contact_install()) {
                finish(69);
                result = 69;
            }
            if (!result && (boot_options & 896) &&
                !agent_install((boot_options & 256) != 0, (boot_options & 512) != 0)) {
                finish(31);
                result = 31;
            }
            if (!result && (boot_options & 8589934592ULL) &&
                !spline_install((boot_options & 17179869184ULL) != 0, (boot_options & 34359738368ULL) != 0)) {
                finish(57);
                result = 57;
            }
            if (!result && (boot_options & 3072) && !ship_install((boot_options & 2048) != 0)) {
                finish(33);
                result = 33;
            }
            if (!result && (boot_options & 24576) && !weapon_install((boot_options & 16384) != 0)) {
                finish(37);
                result = 37;
            }
            if (!result && (boot_options & 4096)) {
                if (!hash_ok(X4P(0xea1e80), 0xb9f,
                             "2db0c3a56629a30189d8112ee5e9dec726ddabec4805380cdb7e8a6ec4c2deff")) {
                    finish(35);
                    result = 35;
                } else {
                    params_enabled = 1;
                }
            }
            if (!result && (boot_options & 32768) && !params_install()) {
                finish(39);
                result = 39;
            }
            if (!result && (boot_options & 458752) &&
                !nav_install((boot_options & 131072) != 0, (boot_options & 262144) != 0)) {
                finish(41);
                result = 41;
            }
            if (!result && (boot_options & 524288) && !velocity_install()) {
                finish(43);
                result = 43;
            }
            if (!result && (boot_options & 7340032) &&
                !shape_install((boot_options & 2097152) != 0, (boot_options & 4194304) != 0,
                               (boot_options & 17592186044416ULL) != 0,
                               (boot_options & 35184372088832ULL) != 0)) {
                finish(45);
                result = 45;
            }
            if (!result && (boot_options & 25165824) && !bullet_install((boot_options & 16777216) != 0)) {
                finish(47);
                result = 47;
            }
            if (!result && (boot_options & 100663296) && !death_install((boot_options & 67108864) != 0)) {
                finish(49);
                result = 49;
            }
            if (!result && (boot_options & 134217728) && !mass_install()) {
                finish(51);
                result = 51;
            }
            if (!result && (boot_options & 1879048192) &&
                !attention_install((boot_options & 536870912) != 0, (boot_options & 1073741824) != 0)) {
                finish(53);
                result = 53;
            }
        }
    }
    p_lua_pushnumber(L, result);
    return 1;
}
/* gate.load_requested: the boot's save load was asked for (phase 0 to 1), with GetUp's extensions ready. */
static int lua_load_requested(lua_State *L) {
    int ok = boot_mode && stats.active && boot_phase == 0 && GetCurrentThreadId() == ui_thread;
    if (ok) {
        ok = getup_extensions_load_ready() && stats.active && boot_phase == 0;
    }
    if (ok) {
        boot_phase = 1;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Lua methods: the gate's own, between the modules' lua/ files ---- */

#include "determinism/random/thread_rng.h"
#include "determinism/random/lua/thread_rng_lua.h"
#include "determinism/scripts/radar/gravidar_wide/gravidar_wide_lua.h"
#include "determinism/scripts/radar/lua/gravidar_posts_lua.h"
/* A Lua argument that is a whole number in 0..2^53: an index. */
static int lua_index_arg(lua_State *L, int at, uint64_t *index) {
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
#include "determinism/scripts/lua/boot_rng_anchor_lua.h"
#include "determinism/scripts/radar/lua/gravidar_round_robin_lua.h"
#include "determinism/navigation/lua/path_determinism_lua.h"
#include "presentation/render/lua/render_rng_lua.h"
#include "determinism/physics/lua/bullet_cadence_lua.h"
#include "presentation/ui/lua/speech_clock_lua.h"
#include "determinism/scripts/npc/lua/speak_timer_lua.h"
#include "presentation/ui/speech_local/speech_local_lua.h"
#include "diagnostics/watches/lua/draw_watch_lua.h"
#include "diagnostics/watches/lua/wreck_watch_lua.h"
#include "diagnostics/watches/motion_watch/motion_watch_lua.h"
#include "determinism/flight/lua/solver_init_lua.h"
#include "determinism/physics/lua/island_order_lua.h"
#include "x4/lua/code_protect_lua.h"
#include "x4/lua/unwind_lua.h"
#include "determinism/physics/lua/contact_orient_lua.h"
#include "diagnostics/traces/lua/fit_rows_lua.h"
#include "diagnostics/watches/lua/bank_watch_win_lua.h"
#include "diagnostics/watches/lua/body_watch_win_lua.h"
#include "diagnostics/watches/lua/health_watch_win_lua.h"
#include "determinism/physics/lua/constraint_trace_lua.h"
#include "diagnostics/transitions/lua/transition_rows_lua.h"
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
#include "presentation/ui/replay/lua/ui_cargo_lua.h"
#include "determinism/random/lua/build_rng_lua.h"
#include "determinism/random/lua/engine_rng_lua.h"
#include "diagnostics/traces/physics_trace/physics_trace_lua.h"
#include "determinism/physics/shape_order/shape_order_lua.h"
#include "presentation/render/character_play/character_play_lua.h"
#include "determinism/random/lua/present_rng_lua.h"
#include "presentation/render/lua/anim_load_lua.h"
#include "determinism/navigation/lua/nav_octree_sites_lua.h"
#include "determinism/navigation/nav_octree/nav_octree_lua.h"
#include "determinism/navigation/nav_mesh/nav_mesh_lua.h"
#include "determinism/physics/lua/body_order_lua.h"
#include "determinism/attention/lua/quiet_cells_lua.h"
#include "determinism/attention/field_scan/field_scan_lua.h"
#include "determinism/attention/region_camera/region_camera_lua.h"
#include "determinism/scripts/radar/lua/gravidar_deadlines_lua.h"
#include "determinism/scripts/radar/lua/gravidar_digest_lua.h"
#include "diagnostics/census/sample_profile/sample_profile_lua.h"
#include "determinism/physics/mass_traffic/mass_traffic_lua.h"
#include "determinism/attention/camera_anchor/camera_anchor_lua.h"
#include "determinism/attention/lua/camera_offset_lua.h"
#include "diagnostics/census/lua/border_census_lua.h"
#include "determinism/attention/lua/camera_perturb_lua.h"
#include "determinism/navigation/lua/travel_snapshot_lua.h"
#include "determinism/navigation/path_parallel/path_parallel_lua.h"
#include "determinism/navigation/lua/path_pass_lua.h"
#include "determinism/navigation/lua/path_stamp_lua.h"
#include "determinism/scripts/radar/lua/gravidar_turn_lua.h"
#include "determinism/scripts/radar/gravidar_players/gravidar_players_lua.h"
#include "determinism/navigation/lua/travel_determinism_lua.h"
#include "determinism/random/lua/job_rng_lua.h"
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
/* gate.poll: the counters and many modules' state as one table; nil off the UI thread. */
static int lua_poll(lua_State *L) {
    gate_stats s;
    if (!x4gate_poll(&s)) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_createtable(L, 0, 12);
    p_lua_pushnumber(L, 2);
    p_lua_setfield(L, -2, "creation_trace_schema");
    p_lua_pushnumber(L, 1);
    p_lua_setfield(L, -2, "creation_rng_schema");
    p_lua_pushnumber(L, 1);
    p_lua_setfield(L, -2, "creation_rng_ack_schema");
    p_lua_pushnumber(L, 2);
    p_lua_setfield(L, -2, "creation_rng_ack2_schema");
    p_lua_pushnumber(L, 1);
    p_lua_setfield(L, -2, "registry_creation_schema");
    p_lua_pushnumber(L, 1);
    p_lua_setfield(L, -2, "registry_origin_schema");
    p_lua_pushnumber(L, 1);
    p_lua_setfield(L, -2, "registry_origin_identity_schema");
    AcquireSRWLockShared(&registry_lock);
    int origin_enabled = registry_origin_enabled, origin_closed = registry_origin_closing;
    LONG64 origin_open = registry_origin_open, origin_restore_open = registry_origin_restore_open,
           origin_failures = registry_origin_failures, origin_peak = registry_origin_peak;
    ReleaseSRWLockShared(&registry_lock);
    p_lua_pushnumber(L, origin_enabled);
    p_lua_setfield(L, -2, "registry_origin_enabled");
    p_lua_pushnumber(L, origin_closed);
    p_lua_setfield(L, -2, "registry_origin_closed");
    p_lua_pushnumber(L, (double)origin_open);
    p_lua_setfield(L, -2, "registry_origin_open");
    p_lua_pushnumber(L, (double)origin_restore_open);
    p_lua_setfield(L, -2, "registry_origin_restore_open");
    p_lua_pushnumber(L, (double)origin_failures);
    p_lua_setfield(L, -2, "registry_origin_failures");
    p_lua_pushnumber(L, (double)origin_peak);
    p_lua_setfield(L, -2, "registry_origin_peak");
    p_lua_pushnumber(L, 2);
    p_lua_setfield(L, -2, "registry_md_schema");
    p_lua_pushnumber(L, registry_pending_count);
    p_lua_setfield(L, -2, "registry_pending_count");
    p_lua_pushnumber(L, registry_md_installed);
    p_lua_setfield(L, -2, "registry_md_installed");
    p_lua_pushnumber(L, registry_md_restored);
    p_lua_setfield(L, -2, "registry_md_restored");
    p_lua_pushnumber(L, registry_md_count);
    p_lua_setfield(L, -2, "registry_md_count");
    p_lua_pushnumber(L, (double)registry_md_failures);
    p_lua_setfield(L, -2, "registry_md_failures");
    p_lua_pushnumber(L, (double)registry_md_order);
    p_lua_setfield(L, -2, "registry_md_order");
    p_lua_pushnumber(L, (double)InterlockedCompareExchange64(&registry_md_open, 0, 0));
    p_lua_setfield(L, -2, "registry_md_open");
    p_lua_pushnumber(L, (double)registry_md_restore_open);
    p_lua_setfield(L, -2, "registry_md_restore_open");
    p_lua_pushnumber(L, (double)registry_md_peak);
    p_lua_setfield(L, -2, "registry_md_peak");
    push_inputs(L);
#define FIELD(name)                      \
    p_lua_pushnumber(L, (double)s.name); \
    p_lua_setfield(L, -2, #name)
    FIELD(issued);
    FIELD(completed);
    FIELD(waits);
    FIELD(report_tick);
    FIELD(game);
    FIELD(real);
    p_lua_pushnumber(L, dynamic_ship_count);
    p_lua_setfield(L, -2, "registry_count");
    p_lua_pushnumber(L, (double)registry_failures);
    p_lua_setfield(L, -2, "registry_failures");
    char registry_manifest[2048], registry_evidence[2048];
    int rm = 0, re = 0;
    for (unsigned i = 0; i < dynamic_ship_count; i++) {
        dynamic_ship *d = &dynamic_ships[i];
        rm += snprintf(registry_manifest + rm, sizeof(registry_manifest) - (size_t)rm, "%s%u/%016llx/%s/%s",
                       i ? "," : "", i + ACTOR_DYNAMIC_FIRST, (unsigned long long)d->handle, d->macro,
                       d->owner);
        re += snprintf(registry_evidence + re, sizeof(registry_evidence) - (size_t)re,
                       "%s%u/%016llx/%llu/%llu/%llu/%llu/%u/%u", i ? "," : "", i + ACTOR_DYNAMIC_FIRST,
                       (unsigned long long)d->handle, (unsigned long long)d->reserved_tick,
                       (unsigned long long)d->bound_tick, (unsigned long long)d->prepared_tick,
                       (unsigned long long)d->first_update_tick, d->first_update_kind, d->late_updates);
    }
    p_lua_pushlstring(L, registry_manifest, (size_t)rm);
    p_lua_setfield(L, -2, "registry_manifest");
    p_lua_pushlstring(L, registry_evidence, (size_t)re);
    p_lua_setfield(L, -2, "registry_evidence");
    char registry_navigation[4096];
    int rn = 0;
    for (unsigned i = 0; i < dynamic_ship_count; i++) {
        nav_sample *v = &registry_first_nav[i];
        if (!v->calls) {
            continue;
        }
        rn += snprintf(registry_navigation + rn, sizeof(registry_navigation) - (size_t)rn,
                       "%s%u/%016llx/%llu/%llu/%u/%016llx/%016llx/%016llx/%016llx/%016llx", rn ? "," : "",
                       i + ACTOR_DYNAMIC_FIRST, (unsigned long long)dynamic_ships[i].handle,
                       (unsigned long long)v->tick, (unsigned long long)v->calls, v->initialized,
                       (unsigned long long)v->time, (unsigned long long)v->deadline_before,
                       (unsigned long long)v->deadline_after, (unsigned long long)v->rng_before,
                       (unsigned long long)v->rng_after);
    }
    p_lua_pushlstring(L, registry_navigation, (size_t)rn);
    p_lua_setfield(L, -2, "registry_navigation");
    p_lua_pushnumber(L, snapshot_bound);
    p_lua_setfield(L, -2, "snapshot_bound");
    p_lua_pushnumber(L, snapshot_prepared);
    p_lua_setfield(L, -2, "snapshot_prepared");
    p_lua_pushnumber(L, snapshot_enrolled);
    p_lua_setfield(L, -2, "snapshot_enrolled");
    p_lua_pushnumber(L, (double)snapshot_failures);
    p_lua_setfield(L, -2, "snapshot_failures");
    /* views: the session's view of each actor (a joiner's package; '-' elsewhere) / the bound views; check:
     * the actor check that refused last (session/snapshot_fixture.h). */
    char views[2][13];
    char boundary[768];
    int boundary_size = snprintf(
            boundary, sizeof(boundary),
            "stage=%s actor=%u tick=%llu ui=%u main=%u view=%u time=%016llx model=%x bind_banks=%u/%u prepare_banks=%u/%u views=%s/%s %s",
            snapshot_prepare_stage, snapshot_attempt_actor, (unsigned long long)snapshot_attempt_tick,
            snapshot_attempt_ui, snapshot_attempt_main, snapshot_attempt_view,
            (unsigned long long)snapshot_attempt_time, snapshot_attempt_model, snapshot_bound_banks.read,
            snapshot_bound_banks.write, snapshot_prepared_banks.read, snapshot_prepared_banks.write,
            join_views_text(join_rx.t.gate.fixture, views[0]),
            join_views_text(snapshot_bound_views, views[1]), snapshot_check);
    if (boundary_size < 0 || (size_t)boundary_size >= sizeof(boundary)) {
        boundary_size = (int)strlen(boundary);
    }
    p_lua_pushlstring(L, boundary, (size_t)boundary_size);
    p_lua_setfield(L, -2, "snapshot_boundary");
    FIELD(wait_game_delta);
    FIELD(max_dt_error);
    FIELD(active);
    FIELD(reason);
    FIELD(restored);
    FIELD(slot);
#undef FIELD
    p_lua_pushnumber(L, (double)path_joins);
    p_lua_setfield(L, -2, "path_joins");
    p_lua_pushnumber(L, path_restored);
    p_lua_setfield(L, -2, "path_restored");
    p_lua_pushnumber(L, (double)rng_seeds);
    p_lua_setfield(L, -2, "rng_seeds");
    p_lua_pushnumber(L, boot_phase);
    p_lua_setfield(L, -2, "boot_phase");
    p_lua_pushnumber(L, (double)(path_boot_passes[0] + path_boot_passes[1]));
    p_lua_setfield(L, -2, "path_boot_passes_menu");
    p_lua_pushnumber(L, (double)path_boot_passes[2]);
    p_lua_setfield(L, -2, "path_boot_passes_load");
    p_lua_pushnumber(L, dt_restored);
    p_lua_setfield(L, -2, "dt_restored");
    p_lua_pushnumber(L, flight_restored);
    p_lua_setfield(L, -2, "flight_restored");
    p_lua_pushnumber(L, (double)flight_calls);
    p_lua_setfield(L, -2, "flight_calls");
    p_lua_pushnumber(L, (double)flight_failures);
    p_lua_setfield(L, -2, "flight_failures");
    p_lua_pushnumber(L, (double)flight_refreshes);
    p_lua_setfield(L, -2, "flight_refreshes");
    p_lua_pushnumber(L, (double)flight_avoidance_truncated);
    p_lua_setfield(L, -2, "flight_avoidance_truncated");
    p_lua_pushnumber(L, (double)flight_inits);
    p_lua_setfield(L, -2, "flight_inits");
    p_lua_pushnumber(L, (double)flight_ctor_calls);
    p_lua_setfield(L, -2, "flight_ctor_calls");
    p_lua_pushnumber(L, flight_ctor_restored);
    p_lua_setfield(L, -2, "flight_ctor_restored");
    p_lua_pushnumber(L, (double)flight_registration_inits);
    p_lua_setfield(L, -2, "flight_registration_inits");
    p_lua_pushnumber(L, (double)shield_refresh_calls);
    p_lua_setfield(L, -2, "shield_refresh_calls");
    p_lua_pushnumber(L, (double)shield_refresh_failures);
    p_lua_setfield(L, -2, "shield_refresh_failures");
    p_lua_pushnumber(L, (double)spline_calls);
    p_lua_setfield(L, -2, "spline_calls");
    p_lua_pushnumber(L, (double)spline_failures);
    p_lua_setfield(L, -2, "spline_failures");
    p_lua_pushnumber(L, spline_restored);
    p_lua_setfield(L, -2, "spline_restored");
    p_lua_pushnumber(L, (double)spline_refreshes);
    p_lua_setfield(L, -2, "spline_refreshes");
    p_lua_pushnumber(L, (double)spline_joins);
    p_lua_setfield(L, -2, "spline_joins");
    p_lua_pushnumber(L, (double)spline_waits);
    p_lua_setfield(L, -2, "spline_waits");
    p_lua_pushnumber(L, (double)spline_timeouts);
    p_lua_setfield(L, -2, "spline_timeouts");
    p_lua_pushnumber(L, spline_join_all);
    p_lua_setfield(L, -2, "spline_join_all");
    p_lua_pushnumber(L, (double)spline_all_joins);
    p_lua_setfield(L, -2, "spline_all_joins");
    p_lua_pushnumber(L, (double)spline_all_waits);
    p_lua_setfield(L, -2, "spline_all_waits");
    p_lua_pushnumber(L, (double)spline_all_timeouts);
    p_lua_setfield(L, -2, "spline_all_timeouts");
    p_lua_pushnumber(L, (double)spline_all_failures);
    p_lua_setfield(L, -2, "spline_all_failures");
    char flight_totals[1024];
    int flight_n = 0;
    for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
        if (actor_is_ship(i + 1)) {
            flight_n += snprintf(flight_totals + flight_n, sizeof(flight_totals) - (size_t)flight_n,
                                 "%s%u/%llu", flight_n ? "," : "", i + 1,
                                 (unsigned long long)flight_samples[i].init_generation);
        }
    }
    p_lua_pushlstring(L, flight_totals, (size_t)flight_n);
    p_lua_setfield(L, -2, "flight_init_totals");
    p_lua_pushnumber(L, LOCKSTEP_RNG_SCHEMA);
    p_lua_setfield(L, -2, "rng_schema");
    p_lua_pushnumber(L, ai_restored);
    p_lua_setfield(L, -2, "ai_restored");
    p_lua_pushnumber(L, (double)ai_calls);
    p_lua_setfield(L, -2, "ai_calls");
    p_lua_pushnumber(L, (double)ai_failures);
    p_lua_setfield(L, -2, "ai_failures");
    p_lua_pushnumber(L, radar_restored);
    p_lua_setfield(L, -2, "radar_restored");
    p_lua_pushnumber(L, (double)radar_calls);
    p_lua_setfield(L, -2, "radar_calls");
    p_lua_pushnumber(L, (double)radar_failures);
    p_lua_setfield(L, -2, "radar_failures");
    p_lua_pushnumber(L, gravidar_restored);
    p_lua_setfield(L, -2, "gravidar_restored");
    p_lua_pushnumber(L, (double)gravidar_frames);
    p_lua_setfield(L, -2, "gravidar_frames");
    p_lua_pushnumber(L, (double)gravidar_waits);
    p_lua_setfield(L, -2, "gravidar_waits");
    p_lua_pushnumber(L, (double)gravidar_timeouts);
    p_lua_setfield(L, -2, "gravidar_timeouts");
    p_lua_pushnumber(L, (double)gravidar_calls);
    p_lua_setfield(L, -2, "gravidar_calls");
    p_lua_pushnumber(L, (double)gravidar_failures);
    p_lua_setfield(L, -2, "gravidar_failures");
    p_lua_pushnumber(L, gravidar_inits);
    p_lua_setfield(L, -2, "gravidar_inits");
    p_lua_pushnumber(L, (double)interrupt_seeds);
    p_lua_setfield(L, -2, "interrupt_seeds");
    p_lua_pushnumber(L, interrupt_restored);
    p_lua_setfield(L, -2, "interrupt_restored");
    p_lua_pushnumber(L, (double)interrupt_calls);
    p_lua_setfield(L, -2, "interrupt_calls");
    p_lua_pushnumber(L, (double)interrupt_failures);
    p_lua_setfield(L, -2, "interrupt_failures");
    p_lua_pushnumber(L, (double)interrupt_step_calls);
    p_lua_setfield(L, -2, "interrupt_step_calls");
    p_lua_pushnumber(L, (double)nested_action_calls);
    p_lua_setfield(L, -2, "nested_action_calls");
    p_lua_pushnumber(L, (double)npc_action_calls);
    p_lua_setfield(L, -2, "npc_action_calls");
    p_lua_pushnumber(L, (double)npc_trigger_calls);
    p_lua_setfield(L, -2, "npc_trigger_calls");
    p_lua_pushnumber(L, (double)npc_cause_calls);
    p_lua_setfield(L, -2, "npc_cause_calls");
    p_lua_pushnumber(L, (double)npc_trigger_seen);
    p_lua_setfield(L, -2, "npc_trigger_seen");
    p_lua_pushnumber(L, (double)npc_trigger_foreign_thread);
    p_lua_setfield(L, -2, "npc_trigger_foreign_thread");
    p_lua_pushnumber(L, (double)npc_trigger_unsupported);
    p_lua_setfield(L, -2, "npc_trigger_unsupported");
    p_lua_pushnumber(L, (double)npc_provenance_calls);
    p_lua_setfield(L, -2, "npc_provenance_calls");
    p_lua_pushnumber(L, (double)npc_provenance_unresolved);
    p_lua_setfield(L, -2, "npc_provenance_unresolved");
    p_lua_pushnumber(L, (double)npc_provenance_unowned);
    p_lua_setfield(L, -2, "npc_provenance_unowned");
    p_lua_pushnumber(L, (double)npc_provenance_failures);
    p_lua_setfield(L, -2, "npc_provenance_failures");
    p_lua_pushnumber(L, (double)npc_provenance_overflows);
    p_lua_setfield(L, -2, "npc_provenance_overflows");
    p_lua_pushnumber(L, (double)npc_pilot_calls);
    p_lua_setfield(L, -2, "npc_pilot_calls");
    p_lua_pushnumber(L, (double)npc_pilot_failures);
    p_lua_setfield(L, -2, "npc_pilot_failures");
    p_lua_pushnumber(L, (double)npc_pilot_overflows);
    p_lua_setfield(L, -2, "npc_pilot_overflows");
    p_lua_pushnumber(L, (double)npc_pilot_foreign);
    p_lua_setfield(L, -2, "npc_pilot_foreign");
    p_lua_pushnumber(L, (double)npc_pilot_unmapped);
    p_lua_setfield(L, -2, "npc_pilot_unmapped");
    p_lua_pushnumber(L, (double)npc_pilot_unreadable);
    p_lua_setfield(L, -2, "npc_pilot_unreadable");
    p_lua_pushnumber(L, (double)npc_pilot_retired);
    p_lua_setfield(L, -2, "npc_pilot_retired");
    p_lua_pushnumber(L, (double)npc_pilot_after_unresolved);
    p_lua_setfield(L, -2, "npc_pilot_after_unresolved");
    p_lua_pushnumber(L, (double)npc_exec_calls);
    p_lua_setfield(L, -2, "npc_exec_calls");
    p_lua_pushnumber(L, npc_exec_restored);
    p_lua_setfield(L, -2, "npc_exec_restored");
    p_lua_pushnumber(L, (double)npc_speak_calls);
    p_lua_setfield(L, -2, "npc_speak_calls");
    p_lua_pushnumber(L, npc_speak_restored);
    p_lua_setfield(L, -2, "npc_speak_restored");
    p_lua_pushnumber(L, (double)npc_speak_seen);
    p_lua_setfield(L, -2, "npc_speak_seen");
    p_lua_pushnumber(L, (double)npc_speak_foreign_thread);
    p_lua_setfield(L, -2, "npc_speak_foreign_thread");
    p_lua_pushnumber(L, (double)npc_speak_unowned);
    p_lua_setfield(L, -2, "npc_speak_unowned");
    p_lua_pushnumber(L, (double)npc_enqueue_calls);
    p_lua_setfield(L, -2, "npc_enqueue_calls");
    p_lua_pushnumber(L, npc_enqueue_restored);
    p_lua_setfield(L, -2, "npc_enqueue_restored");
    p_lua_pushnumber(L, (double)npc_finish_calls);
    p_lua_setfield(L, -2, "npc_finish_calls");
    p_lua_pushnumber(L, npc_finish_restored);
    p_lua_setfield(L, -2, "npc_finish_restored");
    p_lua_pushnumber(L, (double)npc_finish_seen);
    p_lua_setfield(L, -2, "npc_finish_seen");
    p_lua_pushnumber(L, (double)npc_finish_foreign_thread);
    p_lua_setfield(L, -2, "npc_finish_foreign_thread");
    p_lua_pushnumber(L, (double)npc_finish_unowned);
    p_lua_setfield(L, -2, "npc_finish_unowned");
    p_lua_pushnumber(L, (double)npc_ready_calls);
    p_lua_setfield(L, -2, "npc_ready_calls");
    p_lua_pushnumber(L, (double)npc_ready_seen);
    p_lua_setfield(L, -2, "npc_ready_seen");
    p_lua_pushnumber(L, (double)npc_ready_foreign);
    p_lua_setfield(L, -2, "npc_ready_foreign");
    p_lua_pushnumber(L, (double)npc_ready_foreign_thread);
    p_lua_setfield(L, -2, "npc_ready_foreign_thread");
    p_lua_pushnumber(L, npc_ready_restored);
    p_lua_setfield(L, -2, "npc_ready_restored");
    p_lua_pushnumber(L, (double)npc_deadline_calls);
    p_lua_setfield(L, -2, "npc_deadline_calls");
    p_lua_pushnumber(L, (double)npc_deadline_seen);
    p_lua_setfield(L, -2, "npc_deadline_seen");
    p_lua_pushnumber(L, (double)npc_deadline_foreign);
    p_lua_setfield(L, -2, "npc_deadline_foreign");
    p_lua_pushnumber(L, (double)npc_deadline_foreign_thread);
    p_lua_setfield(L, -2, "npc_deadline_foreign_thread");
    p_lua_pushnumber(L, npc_deadline_restored);
    p_lua_setfield(L, -2, "npc_deadline_restored");
    p_lua_pushnumber(L, nested_action_restored);
    p_lua_setfield(L, -2, "nested_action_restored");
    p_lua_pushnumber(L, (double)world_identity_calls);
    p_lua_setfield(L, -2, "world_identity_calls");
    p_lua_pushnumber(L, (double)world_hash_scans);
    p_lua_setfield(L, -2, "world_hash_scans");
    p_lua_pushnumber(L, (double)world_hash_failures);
    p_lua_setfield(L, -2, "world_hash_failures");
    p_lua_pushnumber(L, (double)world_identity_count);
    p_lua_setfield(L, -2, "world_identity_count");
    p_lua_pushnumber(L, (double)world_identity_rev_builds);
    p_lua_setfield(L, -2, "world_identity_rev_builds");
    p_lua_pushnumber(L, (double)world_identity_rev_build_us);
    p_lua_setfield(L, -2, "world_identity_rev_build_us");
    p_lua_pushnumber(L, (double)world_identity_rev_hits);
    p_lua_setfield(L, -2, "world_identity_rev_hits");
    p_lua_pushnumber(L, (double)world_identity_rev_walks);
    p_lua_setfield(L, -2, "world_identity_rev_walks");
    p_lua_pushnumber(L, (double)world_identity_late);
    p_lua_setfield(L, -2, "world_identity_late");
    p_lua_pushnumber(L, (double)world_identity_failures);
    p_lua_setfield(L, -2, "world_identity_failures");
    p_lua_pushnumber(L, world_identity_restored);
    p_lua_setfield(L, -2, "world_identity_restored");
    p_lua_pushnumber(L, interrupt_step_restored);
    p_lua_setfield(L, -2, "interrupt_step_restored");
    p_lua_pushnumber(L, damage_restored);
    p_lua_setfield(L, -2, "damage_restored");
    p_lua_pushnumber(L, (double)damage_calls);
    p_lua_setfield(L, -2, "damage_calls");
    p_lua_pushnumber(L, (double)damage_failures);
    p_lua_setfield(L, -2, "damage_failures");
    p_lua_pushnumber(L, contact_restored);
    p_lua_setfield(L, -2, "contact_restored");
    p_lua_pushnumber(L, (double)contact_calls);
    p_lua_setfield(L, -2, "contact_calls");
    p_lua_pushnumber(L, (double)contact_failures);
    p_lua_setfield(L, -2, "contact_failures");
    p_lua_pushnumber(L, (double)contact_properties_calls);
    p_lua_setfield(L, -2, "contact_properties_calls");
    p_lua_pushnumber(L, contact_properties_restored);
    p_lua_setfield(L, -2, "contact_properties_restored");
    p_lua_pushnumber(L, (double)shape_lifetime_calls);
    p_lua_setfield(L, -2, "shape_lifetime_calls");
    p_lua_pushnumber(L, agent_restored);
    p_lua_setfield(L, -2, "agent_restored");
    p_lua_pushnumber(L, (double)agent_calls);
    p_lua_setfield(L, -2, "agent_calls");
    p_lua_pushnumber(L, (double)agent_failures);
    p_lua_setfield(L, -2, "agent_failures");
    p_lua_pushnumber(L, ship_restored);
    p_lua_setfield(L, -2, "ship_restored");
    p_lua_pushnumber(L, (double)ship_calls);
    p_lua_setfield(L, -2, "ship_calls");
    p_lua_pushnumber(L, (double)ship_failures);
    p_lua_setfield(L, -2, "ship_failures");
    p_lua_pushnumber(L, params_calls);
    p_lua_setfield(L, -2, "params_calls");
    p_lua_pushnumber(L, weapon_restored);
    p_lua_setfield(L, -2, "weapon_restored");
    p_lua_pushnumber(L, (double)weapon_calls);
    p_lua_setfield(L, -2, "weapon_calls");
    p_lua_pushnumber(L, (double)weapon_failures);
    p_lua_setfield(L, -2, "weapon_failures");
    p_lua_pushnumber(L, weapon_registered);
    p_lua_setfield(L, -2, "weapon_registered");
    p_lua_pushnumber(L, params_restored);
    p_lua_setfield(L, -2, "params_restored");
    p_lua_pushnumber(L, (double)params_trace_calls);
    p_lua_setfield(L, -2, "params_trace_calls");
    p_lua_pushnumber(L, (double)params_trace_failures);
    p_lua_setfield(L, -2, "params_trace_failures");
    p_lua_pushnumber(L, nav_restored);
    p_lua_setfield(L, -2, "nav_restored");
    p_lua_pushnumber(L, (double)nav_calls);
    p_lua_setfield(L, -2, "nav_calls");
    p_lua_pushnumber(L, (double)nav_failures);
    p_lua_setfield(L, -2, "nav_failures");
    p_lua_pushnumber(L, nav_inits);
    p_lua_setfield(L, -2, "nav_inits");
    p_lua_pushnumber(L, velocity_restored);
    p_lua_setfield(L, -2, "velocity_restored");
    p_lua_pushnumber(L, (double)velocity_calls);
    p_lua_setfield(L, -2, "velocity_calls");
    p_lua_pushnumber(L, (double)velocity_failures);
    p_lua_setfield(L, -2, "velocity_failures");
    p_lua_pushnumber(L, attention_restored);
    p_lua_setfield(L, -2, "attention_restored");
    p_lua_pushnumber(L, (double)attention_calls);
    p_lua_setfield(L, -2, "attention_calls");
    p_lua_pushnumber(L, (double)attention_failures);
    p_lua_setfield(L, -2, "attention_failures");
    p_lua_pushnumber(L, attention_inits);
    p_lua_setfield(L, -2, "attention_inits");
    p_lua_pushnumber(L, mass_restored);
    p_lua_setfield(L, -2, "mass_restored");
    p_lua_pushnumber(L, (double)mass_calls);
    p_lua_setfield(L, -2, "mass_calls");
    p_lua_pushnumber(L, (double)mass_failures);
    p_lua_setfield(L, -2, "mass_failures");
    p_lua_pushnumber(L, death_restored);
    p_lua_setfield(L, -2, "death_restored");
    p_lua_pushnumber(L, (double)death_calls);
    p_lua_setfield(L, -2, "death_calls");
    p_lua_pushnumber(L, (double)death_failures);
    p_lua_setfield(L, -2, "death_failures");
    p_lua_pushnumber(L, bullet_restored);
    p_lua_setfield(L, -2, "bullet_restored");
    p_lua_pushnumber(L, (double)bullet_calls);
    p_lua_setfield(L, -2, "bullet_calls");
    p_lua_pushnumber(L, (double)bullet_created);
    p_lua_setfield(L, -2, "bullet_created");
    p_lua_pushnumber(L, (double)bullet_failures);
    p_lua_setfield(L, -2, "bullet_failures");
    p_lua_pushnumber(L, (double)bullet_unknown);
    p_lua_setfield(L, -2, "bullet_unknown");
    p_lua_pushnumber(L, (double)bullet_outside);
    p_lua_setfield(L, -2, "bullet_outside");
    p_lua_pushnumber(L, (double)bullet_unsupported);
    p_lua_setfield(L, -2, "bullet_unsupported");
    p_lua_pushnumber(L, shape_restored);
    p_lua_setfield(L, -2, "shape_restored");
    p_lua_pushnumber(L, (double)shape_calls);
    p_lua_setfield(L, -2, "shape_calls");
    p_lua_pushnumber(L, (double)shape_failures);
    p_lua_setfield(L, -2, "shape_failures");
    p_lua_pushnumber(L, shape_inits);
    p_lua_setfield(L, -2, "shape_inits");
    char init_totals[4096];
    int init_n = 0;
    uint64_t extra_calls = 0, dock_calls = 0;
    for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
        if (actor_is_ship(i + 1) || (shape_docking && actor_is_dock(i + 1))) {
            for (unsigned j = 0; j < (actor_is_dock(i + 1) ? SHAPE_RECORDS : 2u); j++) {
                if (j >= 2 && !shape_extra[i - 12][j - 2].record) {
                    continue;
                }
                init_n += snprintf(init_totals + init_n, sizeof(init_totals) - (size_t)init_n, "%s%u/%u/%llu",
                                   init_n ? "," : "", i + 1, j,
                                   (unsigned long long)shape_samples[i][j].init_total);
                if (j >= 2) {
                    extra_calls += shape_samples[i][j].total_calls;
                }
                if (actor_is_dock(i + 1)) {
                    dock_calls += shape_samples[i][j].total_calls;
                }
            }
        }
    }
    p_lua_pushlstring(L, init_totals, (size_t)init_n);
    p_lua_setfield(L, -2, "shape_init_totals");
    p_lua_pushnumber(L, shape_dock_registered);
    p_lua_setfield(L, -2, "shape_dock_registered");
    p_lua_pushnumber(L, shape_extra_registered);
    p_lua_setfield(L, -2, "shape_extra_registered");
    p_lua_pushnumber(L, shape_extra_replaced);
    p_lua_setfield(L, -2, "shape_extra_replaced");
    p_lua_pushnumber(L, (double)extra_calls);
    p_lua_setfield(L, -2, "shape_extra_calls");
    p_lua_pushnumber(L, (double)dock_calls);
    p_lua_setfield(L, -2, "shape_dock_calls");
    p_lua_pushnumber(L, (double)shape_forced_refreshes);
    p_lua_setfield(L, -2, "shape_forced_refreshes");
    /* Observation only: this thread's RNG word, not all of the engine's RNG state. */
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (slots && slots[0]) {
        uint64_t rng = *(uint64_t *)((unsigned char *)slots[0] + 0x318);
        char value[17];
        snprintf(value, sizeof(value), "%016llx", (unsigned long long)rng);
        p_lua_pushlstring(L, value, 16);
        p_lua_setfield(L, -2, "rng");
    }
    return 1;
}
/* gate.stop: finish(1); 1 when X4's code came back. */
static int lua_stop(lua_State *L) {
    p_lua_pushnumber(L, x4gate_stop());
    return 1;
}

/* ---- Reads of X4 memory ---- */

/* The copy goes through an opaque pointer: clang's __try covers faults only inside calls. */
static __attribute__((noinline)) void sample_copy(void *dest, const void *source, size_t bytes) {
    memcpy(dest, source, bytes);
}
static void (*volatile sample_copy_fn)(void *, const void *, size_t) = sample_copy;
/* A read of X4 memory that fails on a fault, seen as X4's original bytes. native_gate_fast_reads (on by
 * default): small reads by a guarded copy, not a system call; reads= then counts only the large ones. */
#define READ_LOCAL_FAST_MAX 4096u
static int read_local(const void *source, void *dest, size_t bytes) {
    if (read_local_fast && bytes <= READ_LOCAL_FAST_MAX) {
        if (!source) {
            return 0;
        }
        __try {
            sample_copy_fn(dest, source, bytes);
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                                    GetExceptionCode() == EXCEPTION_GUARD_PAGE
                            ? EXCEPTION_EXECUTE_HANDLER
                            : EXCEPTION_CONTINUE_SEARCH) {
            return 0;
        }
        fp_patch_view(source, dest, bytes);
        return 1;
    }
    ++*(volatile uint64_t *)&read_local_calls;
    SIZE_T got = 0;
    if (!source || !ReadProcessMemory(GetCurrentProcess(), source, dest, bytes, &got) || got != bytes) {
        return 0;
    }
    fp_patch_view(source, dest, bytes);
    return 1;
}
/* The probe's per-tick samplers (gate.actor, gate.body, shield state): always a guarded copy. */
static int sample_read(const void *source, void *dest, size_t bytes) {
    if (!source) {
        return 0;
    }
    __try {
        sample_copy_fn(dest, source, bytes);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        return 0;
    }
    fp_patch_view(source, dest, bytes);
    return 1;
}
/* count words as %08x each (lowercase), without a snprintf call per word; 0 when out is too small. */
static int hex_words(char *out, size_t capacity, const uint32_t *words, unsigned count) {
    static const char digits[] = "0123456789abcdef";
    if (capacity < (size_t)count * 8u + 1u) {
        if (capacity) {
            out[0] = 0;
        }
        return 0;
    }
    for (unsigned i = 0; i < count; i++) {
        for (unsigned j = 0; j < 8; j++) {
            out[i * 8u + j] = digits[(words[i] >> (28u - 4u * j)) & 15u];
        }
    }
    out[count * 8u] = 0;
    return (int)(count * 8u);
}

/* ---- gate.actor: one sampled ship's state (diagnostic) ---- */

/* The navigation buffers before a UI transform getter refreshes its cache; no raw pointer enters a row. */
static int actor_unavailable(lua_State *L, const char *stage, const void *detail) {
    uintptr_t value = (uintptr_t)detail, base = (uintptr_t)image;
    unsigned long long rva =
            value >= base && X4RB(base, value) < 0x6fa9000 ? (unsigned long long)(X4RB(base, value)) : 0;
    char message[128];
    int n = snprintf(message, sizeof(message), "stage=%s detail_rva=%llx", stage, rva);
    p_lua_pushnil(L);
    p_lua_pushlstring(L, message, (size_t)n);
    return 2;
}
static int lua_dock_actor(lua_State *L, unsigned char *object, unsigned char *controller, double actor) {
    uint64_t hull, id;
    unsigned attention;
    char shield[192], dock[512], out[1024];
    if (!actor_number_is_ship(actor) || actor_components[(unsigned)actor - 1] != object ||
        !read_local(object + 8, &id, 8) || id != actor_ids[(unsigned)actor - 1] || !dock_state_pins() ||
        !dock_controller_state(controller, object, dock) || !read_local(object + 0x280, &hull, 8) ||
        !read_local(object + 0x1ec, &attention, 4) || !shield_state(object, shield)) {
        return actor_unavailable(L, "dock_state", NULL);
    }
    double refresh = p_lua_tonumber(L, 3);
    if (refresh != 0 && (refresh != 1 || !boot_mode || boot_phase != 3 || !shield_refresh_native(object) ||
                         !shield_state(object, shield))) {
        ++shield_refresh_failures;
        return actor_unavailable(L, "dock_shield", NULL);
    }
    int n = snprintf(out, sizeof(out),
                     "attention=%u;hull_bits=%016llx;shield=%s;controller=dock;dock_state=%s", attention,
                     (unsigned long long)hull, shield, dock);
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
static void *(*actor_find_override)(void *, uint64_t, unsigned); /* tests; NULL runs X4's lookup */
static int lua_actor(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    if (!stats.active || GetCurrentThreadId() != ui_thread || !isfinite(number) || number < 1 ||
        number > 2199023255551.0 || floor(number) != number ||
        !hash_ok(X4P(0xced70), 32, "de126e38d2532250fc386f851f355cdb4812bf6b4507ace0549728e27505f268")) {
        return actor_unavailable(L, "guard", NULL);
    }
    typedef void *(*find_fn)(void *, uint64_t, unsigned);
    void *map = *(void **)(X4P(0x6cf1500));
    find_fn find = actor_find_override ? actor_find_override : (find_fn)(X4P(0xced70));
    unsigned char *object = map ? find(map, (uint64_t)number, 4) : NULL;
    unsigned char object_data[0x288], ctrl_data[0xc0];
    if (!sample_read(object, object_data, sizeof(object_data))) {
        return actor_unavailable(L, "object_read", NULL);
    }
    unsigned char *controller;
    memcpy(&controller, object_data + 0x200, 8);
    if (!sample_read(controller, ctrl_data, sizeof(ctrl_data))) {
        return actor_unavailable(L, "controller_read", NULL);
    }
    void *vtable;
    memcpy(&vtable, ctrl_data, 8);
    double actor = p_lua_tonumber(L, 2);
    if (snapshot_configured && actor >= 1 && actor <= 12 && floor(actor) == actor &&
        (!snapshot_actors[(unsigned)actor - 1].enrolled || actor_components[(unsigned)actor - 1] != object ||
         actor_ids[(unsigned)actor - 1] != (uint64_t)number)) {
        return actor_unavailable(L, "snapshot_enrollment", NULL);
    }
    if (actor_number_is_ship(actor) && actor_role((unsigned)actor) == ACTOR_DYNAMIC_SHIP &&
        (!dynamic_ships[(unsigned)actor - ACTOR_DYNAMIC_FIRST].prepared_tick ||
         actor_components[(unsigned)actor - 1] != object ||
         actor_ids[(unsigned)actor - 1] != (uint64_t)number)) {
        return actor_unavailable(L, "dynamic_enrollment", NULL);
    }
    if (vtable == X4P(DOCK_CONTROLLER_VTABLE) || vtable == X4P(UNDOCK_CONTROLLER_VTABLE)) {
        return lua_dock_actor(L, object, controller, actor);
    }
    /* A slot's PlayerController derives from NavigationController: the same fields on the same Agent. */
    int slot_controller = pslot_vtable_is_copy((uintptr_t)vtable);
    if (vtable != X4P(0x2c51158) && !slot_controller) {
        return actor_unavailable(L, "controller_type", vtable);
    }
    unsigned char *slots;
    memcpy(&slots, ctrl_data + 0x30, 8);
    if (actor_number_is_ship(actor)) {
        actor_components[(unsigned)actor - 1] = object;
        memcpy(&actor_ids[(unsigned)actor - 1], object_data + 8, 8);
        if (gravidar_initial && !gravidar_register((unsigned)actor)) {
            finish(64);
            return actor_unavailable(L, "radar_registration", NULL);
        }
        if (agent_installed && slots) {
            agent_samples[(unsigned)actor - 1].agent = slots - 0xad0;
        }
        if (params_enabled && !params_done[(unsigned)actor - 1]) {
            unsigned char *parameters;
            memcpy(&parameters, ctrl_data + 0x40, 8);
            unsigned write_index = *(unsigned *)(X4P(0x2f4b6f4));
            if (!slots || parameters != slots - 0xad0 || write_index > 1 ||
                !agent_identity((unsigned)actor - 1, parameters) ||
                !params_once((params_fn)(X4P(0xea1e80)), (unsigned)actor, controller,
                             parameters + write_index * 0x1a0)) {
                finish(36);
                return actor_unavailable(L, "parameter_initialization", NULL);
            }
        }
    }
    int registered = 0;
    if (flight_installed && actor_number_is_ship(actor)) {
        registered = flight_register((unsigned)actor, slots);
    }
    unsigned index = *(unsigned *)(X4P(0x38f4ee4));
    if (index > 1) {
        return actor_unavailable(L, "state_index", NULL);
    }
    uint32_t state[2][24], cache[16];
    double hull;
    unsigned attention;
    for (unsigned i = 0; i < 2; i++) {
        if (!sample_read(slots + i * 0x1a0, state[i], sizeof(state[i]))) {
            return actor_unavailable(L, "state_read", NULL);
        }
    }
    memcpy(cache, ctrl_data + 0x60, sizeof(cache));
    memcpy(&hull, object_data + 0x280, 8);
    memcpy(&attention, object_data + 0x1ec, 4);
    char out[6144];
    int n = snprintf(out, sizeof(out), "attention=%u;hull=%.17g;index=%u;current=", attention, hull, index);
    n += hex_words(out + n, sizeof(out) - (size_t)n, state[index], 24);
    n += snprintf(out + n, sizeof(out) - (size_t)n, ";previous=");
    n += hex_words(out + n, sizeof(out) - (size_t)n, state[1 - index], 24);
    n += snprintf(out + n, sizeof(out) - (size_t)n, ";cache=");
    n += hex_words(out + n, sizeof(out) - (size_t)n, cache, 16);
    uint64_t hull_bits;
    memcpy(&hull_bits, &hull, 8);
    char shield[192];
    /* native_gate_world_hash_shields: a shield read as the census does (a full recharge is max, time 0). */
    double shield_now = 0;
    const double *shield_at = NULL;
    {
        void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
        if (shield_canonical && tls && tls[0] &&
            read_local((unsigned char *)tls[0] + 0x300, &shield_now, 8) && isfinite(shield_now)) {
            shield_at = &shield_now;
        }
    }
    int shield_ok = shield_state_at(object, shield, shield_at);
    double refresh = p_lua_tonumber(L, 3);
    if (refresh != 0) {
        if (refresh != 1 || !boot_mode || boot_phase != 3 || !actor_number_is_ship(actor) || !shield_ok ||
            !shield_refresh_native(object) ||
            !shield_state_at(object, shield, shield_at)) { /* the session's call: read again as the first */
            ++shield_refresh_failures;
            return actor_unavailable(L, "shield_refresh", NULL);
        }
    }
    n += snprintf(out + n, sizeof(out) - (size_t)n, ";hull_bits=%016llx;shield=%s",
                  (unsigned long long)hull_bits, shield_ok ? shield : "unavailable");
    if (flight_initial) {
        uint32_t angles[2];
        flight_sample *s = registered ? &flight_samples[(unsigned)actor - 1] : NULL;
        if (s && sample_read((unsigned char *)s->model + 0x33c, angles, 8)) {
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=%llu:%08x:%08x",
                          (unsigned long long)s->init_generation, angles[0], angles[1]);
        } else {
            void *model, *model_vtable;
            uint64_t generation =
                    (actor_number_is_ship(actor)) ? flight_samples[(unsigned)actor - 1].init_generation : 0;
            if (!slots || !sample_read(slots - 0xad0 + 0xf10, &model, 8)) {
                return actor_unavailable(L, "steering_model_read", NULL);
            }
            if (!model) {
                n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=none:%llu",
                              (unsigned long long)generation);
            } else if (sample_read(model, &model_vtable, 8)) {
                if (model_vtable == X4P(0x2c4f480)) {
                    n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=spline:%llu",
                                  (unsigned long long)generation);
                }
                /* U::Path::LinearFlightControlModel: an NPC switches to it in some flight states. */
                else if (model_vtable == X4P(0x2c4f610)) {
                    n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=linear:%llu",
                                  (unsigned long long)generation);
                } else if (slot_controller) {
                    n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=slot:%llu:%llx",
                                  (unsigned long long)generation,
                                  (unsigned long long)(X4R((unsigned char *)model_vtable)));
                } else {
                    n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=unsupported:%llx",
                                  (unsigned long long)(X4R((unsigned char *)model_vtable)));
                }
            } else {
                return actor_unavailable(L, "steering_type_read", NULL);
            }
        }
    }
    if (spline_installed) {
        void *model, *model_vtable;
        uint32_t values[4];
        if (!slots || !sample_read(slots - 0xad0 + 0xf10, &model, 8)) {
            return actor_unavailable(L, "spline_model_read", NULL);
        }
        if (model && !sample_read(model, &model_vtable, 8)) {
            return actor_unavailable(L, "spline_type_read", NULL);
        }
        if (model && model_vtable == X4P(SPLINE_ENTRY) - 0x70) {
            if (!spline_state(model, slots - 0xad0, values)) {
                return actor_unavailable(L, "spline_state", model_vtable);
            }
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";spline_state=%08x%08x%08x%08x", values[0],
                          values[1], values[2], values[3]);
        } else {
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";spline_state=none");
        }
    }
    if (agent_installed && actor_number_is_ship(actor) &&
        agent_identity((unsigned)actor - 1, slots - 0xad0)) {
        unsigned char *agent = slots - 0xad0;
        uint32_t limits[24];
        uint64_t stamp;
        for (unsigned j = 0; j < 3; j++) {
            unsigned offset = j * 0x1a0;
            if (!sample_read(agent + offset, limits, sizeof(limits)) ||
                !sample_read(agent + offset + 0x178, &stamp, 8)) {
                break;
            }
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";limits%u=", j);
            n += hex_words(out + n, sizeof(out) - (size_t)n, limits, 24);
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";stamp%u=%016llx", j, (unsigned long long)stamp);
        }
        unsigned char *role, *posts, *pilot, *controlled, skill_byte;
        uint64_t role_index;
        void *controlled_ship, *pilot_vtable;
        if (sample_read(X4P(0x38f4d00), &role, 8) && sample_read(role + 0x1b0, &role_index, 8) &&
            role_index < 64 && sample_read(object + 0x418, &posts, 8) &&
            sample_read(posts + role_index * 16 + 8, &pilot, 8) &&
            sample_read(pilot + 0x308, &controlled, 8) &&
            sample_read(controlled + role_index * 8, &controlled_ship, 8) && controlled_ship == object &&
            sample_read(pilot + 0x3d6, &skill_byte, 1) && sample_read(pilot, &pilot_vtable, 8)) {
            n += snprintf(out + n, sizeof(out) - (size_t)n,
                          ";pilot_piloting=%u;pilot_packed=%02x;pilot_vtable=%llx", skill_byte >> 4,
                          skill_byte, (unsigned long long)(X4R((unsigned char *)pilot_vtable)));
        }
    }
    /* References, flags and padding: never in the portable digest; tells late waypoints from drift. */
    uint64_t refresh_time;
    unsigned refresh_index;
    if (!sample_read(controller + 0xc0, &refresh_time, 8) ||
        !sample_read(controller + 0xc8, &refresh_index, 4)) {
        return actor_unavailable(L, "navigation_refresh", NULL);
    }
    n += snprintf(out + n, sizeof(out) - (size_t)n, ";nav_refresh=%016llx:%u",
                  (unsigned long long)refresh_time, refresh_index);
    for (unsigned j = 0; j < 2; j++) {
        uint32_t tail[0x140 / 4];
        if (!sample_read(slots + (j ? 1 - index : index) * 0x1a0 + 0x60, tail, sizeof(tail))) {
            return actor_unavailable(L, "state_tail", NULL);
        }
        n += snprintf(out + n, sizeof(out) - (size_t)n, ";nav_tail%u=", j);
        n += hex_words(out + n, sizeof(out) - (size_t)n, tail, 0x140 / 4);
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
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
#include "determinism/scripts/lua/interrupt_faults_lua.h"
#include "determinism/random/lua/economy_load_lua.h"
#include "diagnostics/census/lua/build_rows_lua.h"
#include "determinism/flight/lua/flight_lua.h"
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
#include "determinism/scripts/lua/interrupt_lua.h"
#include "diagnostics/world_trace/world_trace_lua.h"
#include "diagnostics/world_trace/world_queue/world_queue_lua.h"
#include "determinism/scripts/lua/world_wait_lua.h"
#include "diagnostics/world_trace/lua/world_action_lua.h"
#include "diagnostics/world_trace/lua/world_values_lua.h"
#include "determinism/random/world/lua/world_find_rng_lua.h"
#include "diagnostics/world_trace/world_position/world_position_lua.h"
#include "diagnostics/world_trace/world_position/lua/world_safe_position_lua.h"
#include "determinism/random/world/lua/world_position_rng_lua.h"
#include "diagnostics/transitions/lua/transition_lua.h"
#include "players/lua/player_origin_lua.h"
#include "diagnostics/transitions/lua/player_getup_lua.h"
#include "players/input/pilot_inputs/pilot_inputs_lua.h"
#include "players/slots/pilot_slots/pilot_slots_lua.h"
#include "players/slots/lua/pilot_room_attention_lua.h"
#include "players/slots/pilot_join/pilot_join_lua.h"
#include "players/input/lua/pilot_device_lua.h"
#include "players/camera/lua/pilot_camera_lua.h"
#include "players/input/pilot_native/pilot_native_lua.h"
#include "players/input/pilot_stock/pilot_stock_lua.h"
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
#include "presentation/ui/replay/ui_replay/ui_replay_lua.h"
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
#include "session/join/join_lua.h" /* hot join (session/join/join.h) */
#include "session/lua/periodic_save_lua.h"
#include "players/factions/lua/research_owner_lua.h"
#include "session/join/lua/join_passes_lua.h"
#include "session/join/lua/join_specdrop_lua.h"
#include "session/join/lua/join_pctl_lua.h"
#include "determinism/physics/lua/shield_state_lua.h"
#include "session/world_hash/world_hash_lua.h"
#include "players/player.h"
#include "determinism/random/lua/ship_lua.h"
#include "determinism/random/lua/actor_all_lua.h"
#include "determinism/navigation/lua/tempzone_local_lua.h"
#include "determinism/creation/lua/guidance_local_lua.h"
#include "presentation/ui/menus/ui_construct/ui_construct_lua.h"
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
#include "determinism/scripts/npc/lua/npc_speak_lua.h"
#include "determinism/scripts/npc/lua/npc_enqueue_lua.h"
#include "determinism/scripts/npc/lua/npc_finish_lua.h"
#include "determinism/scripts/npc/lua/npc_ready_lua.h"
#include "determinism/scripts/npc/lua/npc_deadline_lua.h"
#include "determinism/physics/lua/contact_lua.h"
#include "determinism/physics/lua/contact_properties_lua.h"
#include "determinism/physics/lua/damage_lua.h"
#include "determinism/scripts/radar/gravidar/gravidar_lua.h"
#include "determinism/scripts/radar/lua/radar_lua.h"
#include "determinism/attention/lua/attention_lua.h"
#include "core/net/lua/portable_windows_lua.h"
#include "determinism/float/lua/rotation_win_lua.h"

/* ---- luaopen_x4lan_gate: X4's Lua functions and the method list ---- */

GATE_EXPORT int luaopen_x4lan_gate(lua_State *L) {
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
    METHOD(boot_rng_anchor);
    METHOD(boot_rng_anchor_status);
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
    METHOD(thread_rng);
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
    METHOD(job_rng);
    METHOD(job_rng_status);
    METHOD(job_rng_row);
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
    METHOD(camera_perturb);
    METHOD(camera_perturb_status);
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
    METHOD(draw_watch_add);
    METHOD(draw_watch_frame);
    METHOD(draw_watch_frame_end);
    METHOD(draw_watch);
    METHOD(draw_watch_status);
    METHOD(draw_watch_row);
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
    METHOD(draw_watch_stray);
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
    METHOD(bank_watch);
    METHOD(bank_watch_row);
    METHOD(bank_watch_status);
    METHOD(body_watch);
    METHOD(body_watch_row);
    METHOD(body_watch_status);
    METHOD(health_watch);
    METHOD(health_watch_tick);
    METHOD(health_watch_row);
    METHOD(health_watch_status);
    METHOD(transition_rows);
    METHOD(transition_rows_status);
    METHOD(transition_row);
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
    METHOD(wreck_watch);
    METHOD(wreck_watch_frame);
    METHOD(wreck_watch_row);
    METHOD(wreck_watch_write_row);
    METHOD(wreck_watch_status);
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
    METHOD(ui_cargo);
    METHOD(ui_cargo_status);
    METHOD(ui_cargo_row);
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
    METHOD(body_order);
    METHOD(body_order_status);
    METHOD(body_order_row);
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
    METHOD(anim_load);
    METHOD(anim_load_status);
    METHOD(anim_load_row);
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
    METHOD(nav_octree_sites);
    METHOD(nav_octree_sites_status);
    METHOD(nav_octree_site_row);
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
    METHOD(camera_offset);
    METHOD(camera_offset_status);
    METHOD(camera_anchor);
    METHOD(camera_anchor_keys);
    METHOD(camera_anchor_status);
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
    METHOD(world_trace);
    METHOD(world_trace_status);
    METHOD(world_trace_row);
    METHOD(world_trace_config);
    METHOD(world_queue_trace_config);
    METHOD(world_queue_trace_status);
    METHOD(world_queue_trace_row);
    METHOD(world_wait_trace_config);
    METHOD(world_wait_trace_status);
    METHOD(world_wait_trace_row);
    METHOD(world_wait_rng_config);
    METHOD(world_wait_rng_status);
    METHOD(world_wait_rng_row);
    METHOD(world_action_trace_config);
    METHOD(world_action_trace_status);
    METHOD(world_action_trace_row);
    METHOD(world_values_config);
    METHOD(world_values_cursors);
    METHOD(world_values_status);
    METHOD(world_values_row);
    METHOD(world_values_unknown_row);
    METHOD(world_values_unknown_identity_row);
    METHOD(world_values_unknown_identity_status);
    METHOD(world_find_rng_config);
    METHOD(world_find_rng_status);
    METHOD(world_find_rng_row);
    METHOD(world_safe_position_config);
    METHOD(world_safe_position_cursor);
    METHOD(world_safe_position_status);
    METHOD(world_safe_position_row);
    METHOD(world_position_config);
    METHOD(world_position_cursor);
    METHOD(world_position_status);
    METHOD(world_position_row);
    METHOD(world_position_rng_config);
    METHOD(world_position_rng_cursor);
    METHOD(world_position_rng_status);
    METHOD(world_position_rng_row);
    METHOD(player_transition_config);
    METHOD(player_transition_status);
    METHOD(player_transition_row);
    METHOD(player_transition_watch_config);
    METHOD(player_transition_ticket);
    METHOD(player_transition_watch);
    METHOD(player_transition_queue_evidence_config);
    METHOD(player_transition_queue_evidence_status);
    METHOD(player_transition_queue_evidence_row);
    METHOD(player_transition_prebind_config);
    METHOD(player_transition_prebind_status);
    METHOD(player_transition_prebind_row);
    METHOD(player_origin_config);
    METHOD(player_origin_status);
    METHOD(player_origin_ticket);
    METHOD(player_origin_edge);
    METHOD(player_getup_config);
    METHOD(player_getup_batch);
    METHOD(player_getup_state);
    METHOD(player_getup_status);
    METHOD(player_getup_diagnostic_status);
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
    METHOD(player_controls);
    METHOD(player_throttle);
    METHOD(player_observe_enable);
    METHOD(player_observe);
    METHOD(player_solver_enable);
    METHOD(player_solver_event);
    METHOD(player_request_enable);
    METHOD(player_request_event);
    METHOD(player_request_scope);
    METHOD(player_fire_enable);
    METHOD(player_trigger);
    METHOD(player_target);
    METHOD(player_fire_state);
    METHOD(player_fire_event);
    METHOD(player_trigger_cleanup);
    METHOD(player_launch_enable);
    METHOD(player_launch_event);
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
    METHOD(join_specdrop);
    METHOD(join_specdrop_status);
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
    METHOD(pilot_camera_follow);
    METHOD(pilot_camera);
    METHOD(pilot_camera_status);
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
    METHOD(join_evq_dump);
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
    METHOD(join_buildp);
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
    METHOD(join_bp);
    METHOD(join_porders);
    METHOD(join_gravp_settled);
    METHOD(join_lstn);
    METHOD(join_fobj);
    METHOD(join_srcs);
    METHOD(join_agcb_nav);
    METHOD(join_rprt);
    METHOD(join_bnds);
    METHOD(join_omgs);
    METHOD(join_jobdump);
    METHOD(join_jobcnt_at);
    METHOD(join_unpaired);
#undef METHOD
    return 1;
}

/* ---- The process's exit ---- */

/* The process's end (ExitProcess: reserved is set; not a FreeLibrary): the crash note's EXIT_NOTE only. */
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)instance;
    if (reason == DLL_PROCESS_DETACH && reserved) {
        crash_note_process_exit();
    }
    return TRUE;
}
#ifdef X4_RUST_BRIDGE
#include "x4/rust_bridge.h" /* what the Rust core calls (docs/NATIVE-RUST.md) */
#endif
