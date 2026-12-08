/* Physics trace, part: sites, limits, pins, row records, state and digest helpers. */

/* ---- Sites, limits and pins ---- */

#define PTRACE_CALL 0xba8f0u
#define PTRACE_UPDATE 0x13d3460u
#define PTRACE_ADDED 0xb7230u
#define PTRACE_PERSISTED 0xb7250u
#define PTRACE_SLOTS 2u
#define PTRACE_STOP_REASON 133u
#define PTRACE_BODIES 65536u
#define PTRACE_STEP_RING 8192u
#define PTRACE_BODY_RING 65536u
#define PTRACE_CONTACT_RING 65536u
#define PTRACE_ROW_TICKS_MAX 1000000u
#define PTRACE_CHILD_RING 131072u
#define PTRACE_CHILD_TICKS_MAX 3600u
#define PTRACE_WORDS 13u
#define PTRACE_POINTS 64u
#define PTRACE_STUB_SIZE 0x1000u
static const unsigned ptrace_slots[PTRACE_SLOTS] = {0x2a2ab58u, 0x2a2ab60u}; /* XContactListener slots 2, 3 */
static const unsigned ptrace_targets[PTRACE_SLOTS] = {PTRACE_ADDED, PTRACE_PERSISTED};
static const unsigned ptrace_scenes[3] = {0x38f0748u, 0x38f0740u, 0x38f0738u};
static const struct {
    unsigned rva, size;
    const char *sha;
} ptrace_pins[] = {
        {0xba864u, 0x96u,
         "bac954d4eb804e0307c58e0eab8d461fd8d64b16cd4f32f496d461fdd0af7c5b"}, /* Scene::Step: Update call */
        {0xb4540u, 0x11du,
         "62b4061061c083446c817b3e986821a9a1d5f432688913dc6d58b56b772515bb"}, /* GetBodies */
        {0xb6950u, 0x92u,
         "e44c0a5c4e371ac3fd0d3a11aef0c2ce91278b085732a7c1ddef9c15888198e5"}, /* body lock read */
        {0xb7230u, 0x1du,
         "7a528abe5d453d86f4755a82afec551e75b7fab3e4791e870cb00ed486610d75"}, /* OnContactAdded */
        {0xb7250u, 0x1du,
         "7058941a117d0b6ef7e0cb35bca789d317f1759696a2af94577cd068cb7db720"}, /* OnContactPersisted */
        {0xc5a80u, 0x53u,
         "1419f15b57536e53bcc51c5ab71ac1c515311192b06d8766f4bfb65dcede3882"}, /* XJobSystem::QueueJob */
        {0xc5dc0u, 0x1c2u,
         "614a6031d8ce6f0f9f5fe2dadb158c3c1b5b1fca803a0a82b8d2d8308fb06894"}, /* XBarrier::Wait */
        {0xc6c00u, 0x123u,
         "f3b64e33f727a76d426cb380845b1454d53296388c1ce5662fa29bc8f5ed81e2"}}; /* Scene::Init settings */

/* ---- Row records ---- */

enum {
    PTRACE_ROW_STEP,
    PTRACE_ROW_BODY,
    PTRACE_ROW_CONTACT,
    PTRACE_ROW_CHILD
};
typedef uint32_t (*ptrace_update_fn)(void *, float, int, void *, void *);
typedef void (*ptrace_listener_fn)(void *, void *, void *, void *, void *);
typedef struct {
    uint64_t runtime, key;
    uint8_t klass, which;
} ptrace_id;
typedef struct {
    unsigned char *body;
    ptrace_id id;
    uint64_t shape, mass;
    uint32_t body_id, active, children, words[PTRACE_WORDS];
    uint16_t layer;
    uint8_t motion, flags;
} ptrace_body;
typedef struct {
    uint64_t tick, manager, ids, active, flags, shape, mass, pre, post, cids, cshape, cmass, cpre, cpost,
            cset, corder, ccset, size;
    uint32_t step, result, bodies, keyed, created, local, missing, contacts, ckeyed, ccreated, clocal,
            cforeign, flips, sensors, num;
    uint8_t scene, det;
} ptrace_step_row;
typedef struct {
    uint64_t tick, shape, mass;
    ptrace_id id;
    uint32_t step, body_id, active, children, pre[PTRACE_WORDS], post[PTRACE_WORDS];
    uint16_t layer;
    uint8_t scene, motion, flags;
} ptrace_body_row;
typedef struct {
    uint64_t tick, points;
    ptrace_id id[2];
    uint32_t step, ord, body_id[2], sub[2], base[3], normal[3], depth, count, settings[7];
    uint8_t motion[2], added, flip, sensor;
} ptrace_contact_row;
typedef struct {
    uint64_t tick, part;
    ptrace_id id;
    uint32_t step, index, count, klass, pose[6], user;
    uint8_t scene, type, subtype, readable;
} ptrace_child_row;

/* ---- State ---- */

/* PHYSICS_CHILD rows: the ring (the stepping thread writes, the UI thread reads) and its window. */
static ptrace_child_row *ptrace_child_ring;
static volatile LONG64 ptrace_child_rows;
static unsigned ptrace_child_ticks, ptrace_child_from = 1;
static int ptrace_saved_rows; /* PHYSICS_BODY rows for saved bodies too */
/* The hooks and the row window: UI thread at arming and at the stop. */
static int ptrace_installed, ptrace_restored;
static unsigned ptrace_row_ticks, ptrace_row_from = 1, ptrace_swapped;
static int ptrace_call_done;
static unsigned char *ptrace_stub;
/* The step list's bodies and IDs: the stepping thread. */
static ptrace_body *ptrace_list;
static uint32_t *ptrace_ids;
/* The row rings: the stepping thread writes, the UI thread reads; the row counts are interlocked. */
static ptrace_step_row *ptrace_step_ring;
static ptrace_body_row *ptrace_body_ring;
static ptrace_contact_row *ptrace_contact_ring;
static volatile LONG64 ptrace_step_rows, ptrace_body_rows, ptrace_contact_rows;
/* Failures and calls off the stepping thread (interlocked); steps, contacts, strays (the stepping thread). */
static volatile LONG64 ptrace_failures, ptrace_foreign, ptrace_foreign_steps;
static uint64_t ptrace_steps, ptrace_native, ptrace_contacts, ptrace_stray, ptrace_tick = UINT64_MAX;
static unsigned ptrace_tick_steps;
static const char *ptrace_stage = "idle"; /* the last step of arming, or why the trace failed */
/* The step in progress: the stepping thread. */
static struct {
    int in_step;
    unsigned count;
    LONG64 foreign;
    ptrace_step_row row;
} ptrace_cur;

/* ---- Digest helpers ---- */

/* Counts a failure, which stops the session at the next check. */
static int ptrace_fail(const char *why) {
    ptrace_stage = why;
    InterlockedIncrement64(&ptrace_failures);
    return 0;
}
static uint64_t ptrace_fold(uint64_t h, const uint64_t *words, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        h = lockstep_mix(h ^ words[i] ^ (uint64_t)i * 0x9e3779b97f4a7c15ULL);
    }
    return h;
}
static uint64_t ptrace_pack(const uint32_t *words, unsigned n, uint64_t *out) {
    for (unsigned i = 0; i < n; i += 2) {
        out[i / 2] = (uint64_t)words[i] | (i + 1 < n ? (uint64_t)words[i + 1] << 32 : 0);
    }
    return (n + 1) / 2;
}
