/* Scope flags, part: indices, modes and callback signatures. */

enum {
    SCF_CAMERA,
    SCF_CACHE,
    SCF_RENDER,
    SCF_HOOKS
};
enum {
    SCF_Q_VIEW,
    SCF_Q_CACHE,
    SCF_QUERIES
};
enum {
    SCF_OFF,
    SCF_ON,
    SCF_VERIFY,
    SCF_WALK
};
#define SCF_PAGE 0x1000u
#define SCF_STRIDE 0x40u
#define SCF_STUB 0x20u
#define SCF_CHECK_EVERY 256u
#define SCF_TOP_FRAMES 62u
typedef uint64_t (*scf_fn)(void *, void *, void *, void *);
typedef uint64_t (*scf_cache_fn)(void *, uint64_t, double, uint64_t);
typedef uint64_t (*scf_plain_fn)(void *, void *, void *, uint64_t);
