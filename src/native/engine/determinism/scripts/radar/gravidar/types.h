/* Gravidar, part: the X4 facts, the hook types, the records and the modes the C neighbours, the tests and the
 * Rust port share (included first by the umbrella and by the Rust shell). */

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

/* ---- The overlap's modes and its neighbours (radar/gravidar_shadow.h, gravidar_players.h) */

enum {
    GRAVIDAR_OVERLAP_OFF,
    GRAVIDAR_OVERLAP_EARLY,
    GRAVIDAR_OVERLAP_PASS,
    GRAVIDAR_OVERLAP_BEFORE,
    GRAVIDAR_OVERLAP_AFTER,
    GRAVIDAR_OVERLAP_SHADOW
};
#define GRAVIDAR_OVERLAP_AT_PASS(mode) ((mode) >= GRAVIDAR_OVERLAP_PASS && (mode) <= GRAVIDAR_OVERLAP_SHADOW)
static int gshadow_install(void);
static void gshadow_restore(void);
static void gshadow_window_open(void);
static void gshadow_window_close(void);
static void gshadow_cow(void *unit);
static int gshadow_status(char *out, size_t capacity);
static void gshadow_verify(void *worker); /* determinism/scripts/radar/gravidar_shadow.h */
static int gscan_status(char *out, size_t capacity);
static void gplay_kick(void *worker);
static void gplay_done(void);
/* gravidar_players.h: every player's sector in every pass. */
static void gplay_restore(void);

/* ---- The contact watch (diagnostic) ---- */

#define GRAVIDAR_WATCH_MAX 8u
#define GRAVIDAR_WATCH_RING 128u
enum {
    GRAVIDAR_WATCH_SAVED = 0,
    GRAVIDAR_WATCH_CREATED = 1,
    GRAVIDAR_WATCH_UNMAPPED = 2
};
typedef struct {
    unsigned present, count;
    uint64_t ids[GRAVIDAR_CONTACT_LIMIT];
    uint8_t klass[GRAVIDAR_CONTACT_LIMIT];
} gravidar_watch_set_t;
typedef struct {
    uint64_t tick, unit, ordinal;
    unsigned ok;
    gravidar_watch_set_t sets[8];
} gravidar_watch_row_t;
