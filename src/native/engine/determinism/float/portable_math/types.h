/* Portable math, types: the stop reason, X4 facts, the site record and the sizes the C and Rust sides and the
 * tests share (determinism/float/portable_math.h). Included first by the module, in C and in Rust. */

#include <emmintrin.h>
#include "../portable_math/portable_math.h"

/* ---- Stop reason, X4 facts and the site record ---- */

#define PMATH_STOP_REASON 156u
#define PMATH_FMA3_FLAG X4_RVA_CRT_USE_FMA3
#define PMATH_PAGE_ANCHOR 0x1a00000u
enum pmath_kind {
    PMATH_F1,
    PMATH_F2,
    PMATH_D1,
    PMATH_D2,
    PMATH_P1,
    PMATH_P2,
    PMATH_PD
};
typedef struct {
    const char *name;
    unsigned rva, size, kind;
    const char *sha;
    void *target;
} pmath_site;

/* JOIN_WATCHACOS, printed with the hot join watch's dumps: acosf's calls from the weapon request check's aim
 * angle (identified by their return address), with the step, the argument and the result. */
#define PMATH_ACOS_RET 0x8176e2u
#define PMATH_ACOS_ROWS 2048u
typedef struct {
    uint64_t tick;
    uint32_t x, r;
} pmath_acos_row;
#define PMATH_COUNT ((size_t)29) /* the rows of pmath_sites (c_kept.h checks it) */
#define PMATH_STUB 16u
_Static_assert(PMATH_COUNT *PMATH_STUB <= 0x1000, "stub page");

#define PMATH_MAX_THREADS 4096u
typedef LONG(NTAPI *pmath_next_thread_fn)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);
