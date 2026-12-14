/* Gate, its state: every file-level variable of core/gate.c, one C variable each, in both builds (C-owned:
 * a part in Rust reaches them through x4/rust_imports.h), with the defines and types they need. Included by
 * core/gate.c before the X4 library. */

/* ---- the frame call's addresses and pins; the counters gate.poll copies; the image and the thunk ---- */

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
/* The gate's counters (gate.poll copies them): steps issued and completed, clocks, the stop. */
typedef struct {
    uint64_t issued, completed, waits, report_tick;
    double game, real, wait_game_delta, max_dt_error;
    uint32_t active, reason, restored, slot;
} gate_stats;
static gate_stats stats;
static unsigned char *image, *thunk;

/* ---- the frame call's word, the relay link, the wire ---- */

static uint64_t original_word, patched_word;
static SOCKET connection = INVALID_SOCKET;
static char secret[33], digest[65];
static char proposal[9] = "00000000", inputs[2][9] = {"00000000", "00000000"};
/* Protocol 2 (two clients) is the default; 3 (gate.wire) carries blobs for more. Pair features need 2. */
static unsigned wire_version = 2, wire_clients = 2;
/* Protocol 4 (core/net/lookahead.h): a permit window of k ticks over protocol 3 (gate.lookahead). */
static unsigned wire_lookahead;
static char blob_proposal[GATE_BLOB_HEX_MAX + 1], blob_staged[GATE_BLOB_HEX_MAX + 1];
static char blob_inputs[GATE_CLIENTS_MAX][GATE_BLOB_HEX_MAX + 1];
static uint64_t blob_staged_tick;
static int blob_staged_set;
static DWORD ui_thread, main_thread;
static unsigned timeout_ms;
/* The common load may outlast a normal permit. Zero keeps the normal timeout. */
#define FIRST_WAIT_MAX_MS 900000u
static unsigned first_wait_ms;
static int installed, used;

/* ---- check turns ---- */

static unsigned gate_check_stride = 1; /* gate.check_stride: measurement only */
/* The ten modules whose checks read the most code check at every Nth gate tick, each at another one.
 * Every other check, every failure counter and gate_sites_owned stay on every tick (docs/OVERHEAD.md). */
#define GATE_CHECK_TURNS 16u
static unsigned gate_check_turns = GATE_CHECK_TURNS;
static uint64_t
        gate_check_calls; /* gate ticks with checks (also before the first step and in render-only frames) */

/* ---- the serial pathing pass ---- */

static double previous_game;
static unsigned __int128 path_original, path_patched;
static int path_installed, path_restored;
static uint64_t path_joins;
static unsigned path_options;
static uint64_t rng_seeds;
/* Open from a pass's release to its join: another thread running then is one of its batch jobs. */
static volatile LONG path_pass_open;

/* ---- the snapshot boot ---- */

/* The boot owns the fixed dt itself; never with the older fixed-tick DLL.
 * Phases: 0 menu, 1 load requested, 2 loading seen, 3 first live frame admitted. */
static int boot_mode, boot_phase, boot_adopted, dt_installed, dt_restored;
static uint64_t saved_dt_bits, fixed_dt_bits;
static ULONGLONG boot_started;
/* The longest from the gate's start to the end of the save load: a busy save takes minutes. Past it the gate
 * stops at the next boot frame (26); the load-time keying modules take it as their bound too. */
#define BOOT_LIMIT_MS 600000ULL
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

/* ---- render-only and midstep frames (presentation/render: render_frames.h, render_midstep.h) ---- */

static volatile LONG rf_frame_open;
/* Midstep frames (presentation/render/render_midstep.h): drawn between the pathing join and the simulation.
 * The main thread writes the periods (QPC units); rmid_open while the MoveWorker draws one. */
static volatile LONG rmid_open;
static volatile LONG64 rmid_period; /* the steps' period, a moving mean */
static volatile LONG64 rmid_unit; /* the display clock's step unit under 'even' pacing; 0 none */
static volatile LONG64 rmid_unit_gap; /* the same for the gap after the running step; 0: rmid_unit */
static volatile LONG64 rmid_window_mean_us; /* the last second's mean step period; 0 until it has enough */
static double rmid_s;
static int64_t rmid_present;
static int rmid_installed;

/* ---- pins: the kept passes (core/gate/pins.h) ---- */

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

/* ---- the declared state's digest (gate.sha256) ---- */

#ifndef X4MP_RUST_GATE /* pins.h in Rust: the Rust state's field under this name (core/gate/rust.h) */
static BCRYPT_ALG_HANDLE digest_alg;
#endif

/* ---- reads and play mode ---- */

static int read_local_fast;
/* native_gate_play_mode (on in real games): no observer sample tables; keys, digests and captures stay. */
static int gate_play_mode;

/* ---- function coverage, the Windows side (core/gate/coverage_entry.h, coverage_win.h) ---- */

static HANDLE cov_file = INVALID_HANDLE_VALUE;
#define COV_PAGES 2048u
static uintptr_t cov_pages[COV_PAGES];
static DWORD cov_page_old[COV_PAGES];
static unsigned cov_page_count;
static PVOID cov_veh;
/* .text of the running image, from its own section table: the builds' .text sizes differ. */
static const unsigned char *cov_text_image;
static uintptr_t cov_text_lo, cov_text_hi;

/* ---- the original-byte view (core/gate/view.h) ---- */

static const unsigned char *volatile fp_view_image, *volatile fp_view_lo, *volatile fp_view_hi;

/* ---- the sites the gate owns (core/gate/owned.h) ---- */

static const char *gate_unowned_detail; /* recorded at stop reason 3 */

/* ---- the frame (core/gate/frame.h) ---- */

static uint64_t path_boot_passes[3]; /* passes released natively in boot phases 0-2 (loading frames) */

/* ---- gate.actor (core/gate/actor.h) ---- */

static void *(*actor_find_override)(void *, uint64_t, unsigned); /* tests; NULL runs X4's lookup */
