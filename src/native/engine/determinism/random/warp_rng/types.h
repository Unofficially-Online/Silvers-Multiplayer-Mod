/* Warp RNG, part: the X4 sites and pins, the limits and the records (determinism/random/warp_rng.h). Both builds
 * include it: the C module (the Linux gate's too, with WR_OWN_PLATFORM) and the Rust shell. */

/* ---- Sites and pins ---- */

/* The Linux gate (linux/gate_warp_rng.h) defines the entry, the pins and its own dispatch, arming, check and
 * restore; the constructor's poster attribution is Windows only. */
#ifndef WR_OWN_PLATFORM
#define WR_ENTRY 0x2baa8d0u /* U::WarpEvent's Dispatch slot */
#define WR_DISPATCH X4_RVA_WARP_EVENT_DISPATCH /* U::WarpEvent::Dispatch */
#define WR_DISPATCH_SIZE 0xc8u
#define WR_DISPATCH_SHA "521c91033742570080476acc3650f7b916bcc7726216f54d0fd152a52abb364a"
#define WR_PLACE 0x6cf960u /* OnWarpEvent: record check, radius, safe-position call */
#define WR_PLACE_SIZE 0x104u
#define WR_PLACE_SHA "dacde89f262dbd7a6bfd7152231a26f9c59b254cd4221b084cdb275886d959c2"
#define WR_DIRECTION 0x836ff3u /* safe-position search: the push direction, given or drawn */
#define WR_DIRECTION_SIZE 0x13eu
#define WR_DIRECTION_SHA "72acb12698119311549d768cef8ae340f9f38623b930c4d70e3c2c537d74aaff"
#define WR_CTOR 0x9a9d00u /* U::WarpEvent constructor (out of line) */
#define WR_CTOR_SIZE 0x17au
#define WR_CTOR_SHA "795761efaf244531268cb102685a18a944ed6b0631bc302f9cd6a3de38e49473"
#define WR_CTOR_TAIL_SHA "3dddcfb71f432dcefb88382a28c6b5a96ecba740aa56af067279d7c0d4ce2805" /* +5.. */
#define WR_CTOR_THUNK 2976u
#define WR_FRAME_SITE 0x5cf1cbu /* the gate poster's WarpEvent construction (return RVA) */
/* its product A*B, the copy of it and the call */
#define WR_FRAME_BLOCK 0x5cf091u
#define WR_FRAME_BLOCK_SIZE 0x13au
#define WR_FRAME_BLOCK_SHA "f48bdaeb1ecd3538bde17180fa91a1fab463ac2deac9eaac8bd09a8490897eca"
/* U::Component::GetTransformRelativeTo (determinism/navigation/path_transforms.h's PTF_GTR) */
#define WR_GTRT X4_RVA_COMPONENT_TRANSFORM_RELATIVE_TO
#define WR_GTRT_SIZE 0x465u
#define WR_GTRT_SHA "6e28847e1ab6eb2e206ec564645b32dee94a0fdd2eefe0884bdedad46da1ad90"
#define WR_GTRT_ADDR (X4P(WR_GTRT))
#define WR_NOW(p)                                                                                         \
    do {                                                                                                  \
        unsigned char *s_ = NULL, *b_ = NULL;                                                             \
        if (read_local((unsigned char *)NtCurrentTeb() + 0x58, &s_, 8) && s_ && read_local(s_, &b_, 8) && \
            b_)                                                                                           \
            read_local(b_ + 0x300, (p), 8);                                                               \
    } while (0)
#endif

/* ---- Limits and records ---- */

#define WR_POSTERS 4096u
#define WR_DOMAIN 0x58344c5741525052ULL /* "X4LWARPR" */
#define WR_ORDINALS 512u
#define WR_RING 4096u
#define WR_STOP_REASON 143u
#define WR_WATCH_RING 256u
/* the gate poster's stack bytes below its transform: its A, B and A*B */
#define WR_FRAME_BYTES 0xc0u
#define WR_FRAMES 64u
enum {
    WR_OFF,
    WR_SPLIT,
    WR_OBSERVE
};
enum {
    WR_ROW_WARP,
    WR_ROW_WATCH
};
typedef void (*wr_fn)(void *, void *, void *, double);
typedef struct {
    uint64_t tick, key, space, natural, word;
    uint32_t ordinal, draws;
    uint8_t klass, flag, direction, keyed;
    uint64_t time, now, zone, posted;
    uint32_t site;
    uint8_t thread;
    uint8_t kind;
    uint32_t watch;
} wr_row_t;
typedef struct {
    unsigned char transform[0x40], record[0x40], pointed[16], frame[WR_FRAME_BYTES], own[0x40], up[0x40],
            rel[5][16];
    uint8_t has_transform, has_record, has_pointed, has_frame, has_own, has_up;
    uint64_t parent, grand, ids[6];
    uint32_t rel_mask;
} wr_watch_t;
/* GetTransformRelativeTo(a, out, time, b, flag): one C prototype fits both executables' conventions. */
typedef void *(*wr_gtrt_fn)(void *, void *, double, void *, unsigned char);
#define WR_PARENT X4_OFF_COMPONENT_PARENT /* the live parent (both executables) */
/* rel: the gate poster's GetTransformRelativeTo positions at the construction, on its thread at its time:
 * [0] ship to gate (the poster's A before its clamp), [1] ship to its parent, [2] gate to its parent,
 * [3] ship to its grandparent, [4] gate to its grandparent. ids: ship, gate and those parents (runtime). */
#define WR_RELS 5u
typedef struct {
    uintptr_t event;
    uint64_t tick;
    unsigned char bytes[WR_FRAME_BYTES], rel[WR_RELS][16];
    uint32_t rel_mask;
    uint64_t ids[6];
} wr_frame_t;
typedef struct {
    uint64_t key;
    uint32_t count;
} wr_slot_t;
typedef void *(*wr_ctor_fn)(void *, void *, void *, void *, unsigned char, unsigned char);
typedef struct {
    uintptr_t event;
    uint64_t tick;
    uint32_t site;
    uint8_t thread;
} wr_poster_t;
