#include "diagnostics/mem_count/session.h"
/* World census part: the types and constants tests and neighbours use. Included first by session/world_hash.h
 * and by the generated rust.h. */

#include "session/world_nav.h"

#define WORLD_HASH_CREATED_MAX 524288u /* CREATED_LIVE */
#define WORLD_HASH_DOMAINS 4u
#define WORLD_HASH_PAGE 12u
#define WORLD_TIMING_BYTES 96u
typedef struct {
    uint64_t runtime, saved, parent;
    unsigned type, flags;
    unsigned ctl; /* its movement controller's vtable RVA (+0x200; 0 none): the full record's k file */
    unsigned char hash[WORLD_HASH_DOMAINS][32];
    unsigned char timing[WORLD_TIMING_BYTES], timing_length;
    unsigned char nav_raw[WORLD_NAV_RAW_BYTES], nav_raw_length;
    /* The census record reuses these bytes from the health hash input. */
    uint64_t raw_hull, raw_shield, raw_shield_changed;
    unsigned char raw; /* bit 0 hull, bit 1 shield and changed time */
} world_hash_item;
typedef struct {
    unsigned char data[1024];
    unsigned length;
} world_hash_data;
#define WORLD_HASH_WATCH_MAX 64u
typedef struct {
    uint64_t saved, runtime;
    void *object;
    world_hash_data data[WORLD_HASH_DOMAINS];
} world_hash_watch;
typedef struct {
    uintptr_t vtable;
    unsigned flags;
} world_class_cache;
typedef struct {
    uint32_t read, write;
} world_bank_phase;
typedef struct {
    unsigned rva, length;
    const char *sha;
} world_nav_pin;
typedef void *(*world_hash_find_fn)(void *, uint64_t, unsigned);
/* The record writer's job: the publish tick fills it, the writer thread reads it (record.h). */
typedef struct {
    char *buffer;
    size_t head, length;
    unsigned rows;
    int full;
    WCHAR path[MAX_PATH], kpath[MAX_PATH];
    volatile LONG ok;
} world_record_job_t;
/* A temp zone without a parent counts as gone: X4 has detached it and deletes it later, and it is in no save,
 * so a hot joiner has none. Every client counts it as gone, Windows and Linux alike. */
#define WORLD_DEAD_ZONE_TYPE 0x2b66080u
/* X4's camera anchor (the save's <cameraanchor>) belongs to each client's own view: the camera views connect
 * it under what each player watches. So the census reads it, its children and theirs as absent, at every
 * capture part. Linux: the same rule in linux/gate_world.h. */
#define WORLD_UNIVERSE 0x3d198f8u /* g_Universe */
#define WORLD_CAMERA_ANCHOR 0x428u /* Universe: the camera anchor scene */
#define WORLD_VIEW_DEPTH 3u /* the anchor, its children and theirs */
#define WORLD_RECORD_KEEP_MAX 16u
#define WORLD_RECORD_ROW 171u /* 120 bytes plus three 16-digit fields with separators */
/* a capture with more changed objects (tick 1: all of them) keeps the first rows */
#define WORLD_RECORD_ROWS_MAX 131072u
