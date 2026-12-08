/* Step trace, part: the record sizes and layouts, the ring, the watched IDs, the counts. */

/* ---- Record sizes, layouts and state ---- */

/* The base record: 25 rows (the arguments, the model, the Agent and the pose banks before and after). */
#define ST_IDS 4u
#define ST_RECORDS 512u /* FR17: four ships over 60 ticks; the ring is taken from the heap at arming */
#define ST_MODEL_BYTES 0x200u
#define ST_AGENT_BYTES 0x540u
#define ST_POSE_BYTES 0x340u /* both banks */
#define ST_CHUNK 0x100u
/* args, model before 2, model after 2, agent before 6, agent after 6, pose before 4, pose after 4 */
#define ST_CHUNKS 25u
#define ST_CHAIN_WORDS 56u
#define ST_CHAIN_TAG 0x46523801u /* "FR8", layout 1 */
#define ST_CHAIN_HEAD 21u
#define ST_CHAIN_SLOTS 5u
#define ST_LIVE 64u
/* part=spline (FR9): the model's path spline after the step; its layout: the history file. */
#define ST_SPLINE_SEGMENTS 5u
#define ST_SPLINE_SEGMENT 0xa0u
#define ST_SPLINE_BYTES (0x38u + ST_SPLINE_SEGMENTS * 8u + ST_SPLINE_SEGMENTS * ST_SPLINE_SEGMENT) /* 0x380 */
#define ST_SPLINE_CHUNKS 4u
/* part=formation (FR17): the formation target's calls; their word layout: the history file. */
#define ST_FM_ENTRIES 3u
#define ST_FM_WORDS 128u
#define ST_FM_TAG 0x46521701u /* "FR17", layout 1 */
#define ST_FM_CHUNKS (ST_FM_ENTRIES * ST_FM_WORDS * 4u / ST_CHUNK) /* 6 */
#define ST_FM_MEMBERS 0x48
#define ST_FM_SHAPE 0x60
#define ST_BANK_STRIDE 0x1a0u
/* part=path (FR18, layout 2 from FR20): the path point's conversions; their word layout: the history file. */
#define ST_PT_ENTRIES 3u
#define ST_PT_WORDS 512u
#define ST_PT_TAG 0x46521802u /* "FR18", layout 2 (FR20) */
#define ST_PT_CHUNKS (ST_PT_ENTRIES * ST_PT_WORDS * 4u / ST_CHUNK) /* 24 */
#define ST_PT_SCRATCH 172u
#define ST_PT_LEVELS 8u
#define ST_PT_LEVEL_WORDS 20u
#define ST_PT_REF_LEVELS 192u
#define ST_PT_FRAME_LEVELS (ST_PT_REF_LEVELS + ST_PT_LEVELS * ST_PT_LEVEL_WORDS) /* 352 */
#define ST_OBJ_CONTROLLER 0x200
#define ST_OBJ_PARENT 0x70
/* part=settarget (FR19): the Linear model's SetTarget calls; their word layout: the history file. */
#define ST_SG_ENTRIES 4u
#define ST_SG_WORDS 128u
#define ST_SG_TAG 0x46521901u /* "FR19", layout 1 */
#define ST_SG_CHUNKS (ST_SG_ENTRIES * ST_SG_WORDS * 4u / ST_CHUNK) /* 8 */
/* part=pathset (FR20, Windows only): the path builder's calls; their word layout: the history file. */
#define ST_PS_ENTRIES 12u /* FR25: 2 before (FR20..FR24) */
#define ST_PS_WORDS 256u
#define ST_PS_FRAMES 32u
#define ST_PS_TAG 0x46522001u /* "FR20", layout 1 */
#define ST_PS_CHUNKS (ST_PS_ENTRIES * ST_PS_WORDS * 4u / ST_CHUNK) /* 48 */
/* part=hwcap (FR21): the Highway's point map and the memory it reads; the layout: the history file. */
#define ST_HW_WORDS 2048u
#define ST_HW_TAG 0x46522101u /* "FR21", layout 1 */
#define ST_HW_CHUNKS (ST_HW_WORDS * 4u / ST_CHUNK) /* 32 */
#define ST_HW_BASE 0x500u
#define ST_HW_BLOCKS 128u
/* FR21 and FR22: path-set entries of the calls that add and clear path points (tag ST_PC_TAG). */
#define ST_PC_TAG 0x46522102u
/* FR24: path-set entries of the pending points' creations (tag ST_OC_TAG). */
#define ST_OC_TAG 0x46522401u
#ifndef ST_OC_LAYOUT
#define ST_OC_LAYOUT 0u
#endif
/* FR25: the AI position chain: path-set entries (ST_SP_TAG) and the solver's captures (part=spcap). */
#define ST_SP_TAG 0x46522501u
#define ST_SP_CAP_TAG 0x46522502u
#define ST_SP_CAPS 2u
#define ST_SP_WORDS 2048u
#define ST_SP_BOX_FIRST 64u
#define ST_SP_BOX_WORDS 28u
#define ST_SP_BOXES 70u
#define ST_SP_CHUNKS (ST_SP_CAPS * ST_SP_WORDS * 4u / ST_CHUNK) /* 64 */
#define ST_SP_DEPTH 8u
#define ST_SP_ENTITY 0x120 /* the AI context's entity (both) */
#ifndef ST_SP_AI_VALUE
#define ST_SP_AI_VALUE 0xa8 /* a context Value's payload is the context plus this (Linux 0xa0) */
#endif
#ifndef ST_SP_LAYOUT
#define ST_SP_LAYOUT 0u
#endif
typedef void (*st_hier_fn)(void *, void *, void *, uint64_t);
typedef void (*st_sg_fn)(void *, const void *, void *, void *);
typedef void (*st_step_fn)(void *, const void *, float, double);
typedef uint64_t (*st_fm_fn)(void *, void *, uint64_t, double);
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, key;
    uint32_t ordinal, thread, has_agent;
    float dt;
    double time;
    uint32_t banks_pre[2], banks_post[2];
    unsigned char vector[16], model_pre[ST_MODEL_BYTES], model_post[ST_MODEL_BYTES],
            agent_pre[ST_AGENT_BYTES], agent_post[ST_AGENT_BYTES];
    unsigned char pose_pre[ST_POSE_BYTES], pose_post[ST_POSE_BYTES];
    uint32_t chain[ST_CHAIN_WORDS];
    unsigned char spline[ST_SPLINE_BYTES]; /* [0..4) n, [8..0x38) header, then starts, then segments */
    uint32_t formation[ST_FM_ENTRIES * ST_FM_WORDS]; /* FR17 */
    uint32_t path[ST_PT_ENTRIES * ST_PT_WORDS]; /* FR18 */
    uint32_t settarget[ST_SG_ENTRIES * ST_SG_WORDS]; /* FR19 */
    uint32_t pathset[ST_PS_ENTRIES * ST_PS_WORDS]; /* FR20 */
    uint32_t hwcap[ST_HW_WORDS]; /* FR21 */
    uint32_t spcap[ST_SP_CAPS * ST_SP_WORDS]; /* FR25 */
} st_record_t;
/* FR9: the model's spline after the step, read only. */
static void st_spline_read(const unsigned char *model, unsigned char *out) {
    memset(out, 0, ST_SPLINE_BYTES);
    if (!read_local(model + ST_MODEL_SPLINE, out + 8, 0x30)) {
        memset(out, 0xff, ST_SPLINE_BYTES);
        return;
    }
    uint64_t begin, end, starts;
    memcpy(&begin, out + 8 + 0x10, 8);
    memcpy(&end, out + 8 + 0x18, 8);
    memcpy(&starts, out + 8 + 0x28, 8);
    const uint64_t n = (end > begin && (end - begin) % ST_SPLINE_SEGMENT == 0 && end - begin <= 0x100000)
                               ? (end - begin) / ST_SPLINE_SEGMENT
                               : 0;
    const uint32_t n32 = (uint32_t)n, m = n32 < ST_SPLINE_SEGMENTS ? n32 : ST_SPLINE_SEGMENTS;
    memcpy(out, &n32, 4);
    if (!m) {
        return;
    }
    if (!starts || !read_local((const void *)(uintptr_t)starts, out + 0x38, m * 8u)) {
        memset(out + 0x38, 0xff, m * 8u);
    }
    if (!read_local((const void *)(uintptr_t)begin, out + 0x38 + ST_SPLINE_SEGMENTS * 8u,
                    m * ST_SPLINE_SEGMENT)) {
        memset(out + 0x38 + ST_SPLINE_SEGMENTS * 8u, 0xff, m * ST_SPLINE_SEGMENT);
    }
}
/* The read and written pathing bank index (0xffffffff when unreadable). */
static void st_banks(uint32_t out[2]) {
    if (!read_local(ST_BANK_READ, &out[0], 4)) {
        out[0] = 0xffffffffu;
    }
    if (!read_local(ST_BANK_WRITE, &out[1], 4)) {
        out[1] = 0xffffffffu;
    }
}
/* State: the ring and the watched IDs (UI thread at arming; a ship's records by the thread that steps it). */
static st_record_t *st_ring; /* ST_RECORDS records, calloc at the first arming, kept */
static uint64_t st_ids[ST_IDS], st_ordinals[ST_IDS], st_ordinal_tick[ST_IDS];
static unsigned st_id_count, st_installed, st_restored;
/* Ticks 1..st_ticks; step_trace_arm(N) beyond ST_TICKS_DIRECT traces the ST_WINDOW_TICKS ending at N (st_from
 * = N - 59), which one ship's records keep within ST_RECORDS (diagnostic, e.g. a cross-platform split at tick
 * 1890). */
#define ST_TICKS_DIRECT 600u
#define ST_WINDOW_TICKS 60u
#define ST_TICKS_MAX 1000000u
static uint64_t st_ticks = 3, st_from = 1;
static volatile LONG64 st_records, st_calls, st_watched_calls, st_dropped;
static void *st_native; /* the step the entry held */
static const char *st_stage = "idle";
static int st_slot_swap(void *expected, void *value);
/* FR8: the platform's sites (ST_CHAIN_SITE_COUNT of them), their arming, restoration and ownership. */
static unsigned st_chain_wanted, st_chain_installed, st_chain_restored, st_chunks = ST_CHUNKS;
static const char *st_chain_stage = "off";
static volatile LONG64 st_chain_hits[ST_CHAIN_SITE_COUNT], st_chain_recorded, st_chain_no_slot;
static int st_chain_arm(void);
static void st_chain_restore(void);
static int st_chain_owned(void);
static const char *st_chain_site_name(unsigned i);
