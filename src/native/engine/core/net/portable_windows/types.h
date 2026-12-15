#include "diagnostics/mem_count/session.h"
/* Portable Windows exporter, part: frame protocol, local guard, identity and inverse records. */

#include "core/net/portable_state.h"
#define PORTABLE_SCHEMA_SHA "57edd192fe98d5daa46df95e7d84d17a76976a51776cf06fcf9e4e5e8e5dde3e"
#define PORTABLE_CAPTURE_LIMIT 120u
#define PORTABLE_UNPAUSED_RVA 0x6b60e48u

/* Local guards held while a frame is kept; never part of the portable bytes or the identity. */
typedef struct {
    uint64_t game, real, unpaused, speed;
    uintptr_t frame, table;
    uint32_t loading;
    world_bank_phase banks;
} portable_native_hold;

typedef struct {
    uint64_t saved, runtime;
    unsigned char *object;
    unsigned slot, imports;
} portable_native_identity;
typedef struct {
    uint64_t saved, runtime;
} portable_native_inverse;
