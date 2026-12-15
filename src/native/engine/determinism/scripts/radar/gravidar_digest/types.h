#include "diagnostics/mem_count/session.h"
/* Gravidar digest, part: the module's types and constants; it defines no variable and no function.
 * Included first by gravidar_digest.h. The Rust port's shell (rust.h) includes it too, so C and Rust read one
 * layout. */

/* ---- Constants ---- */

#define GDIG_WORKER X4_RVA_GRAVIDAR_INSTANCE
#define GDIG_VTABLE X4_RVA_GRAVIDAR_VTABLE
#define GDIG_ACTIVE X4_RVA_ACTIVE_GRAVIDAR_UNIT_VTABLE /* AI::ActiveGravidarUnit::vftable */
#define GDIG_SECTOR X4_RVA_SECTOR_VTABLE /* U::Sector::vftable */
#define GDIG_BUCKETS X4_GRAVIDAR_UNIT_BUCKETS
#define GDIG_NODE_CAP 200000u
#define GDIG_SECTOR_CAP 4096u
#define GDIG_TABLE 131072u
#define GDIG_RING 32768u
#define GDIG_ROW_TICKS_MAX 1000000u
enum {
    GDIG_ROW_ACTIVE = 0,
    GDIG_ROW_PASSIVE = 1,
    GDIG_ROW_SECTOR = 2
};
typedef struct {
    uint64_t key, times;
    uint32_t factor, extra;
    uint8_t kind;
} gdig_last_t;
typedef struct {
    uint64_t tick, key, v[3];
    uint32_t factor, extra;
    uint8_t kind, klass, first;
} gdig_row_t;
