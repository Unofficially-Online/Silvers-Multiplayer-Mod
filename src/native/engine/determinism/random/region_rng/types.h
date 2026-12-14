/* Region RNG, part: the module's types and constants; it defines no variable and no function.
 * Included first by region_rng.h. */

/* ---- Constants ---- */

#define REGION_RNG_DOMAIN 0x58344c524547494eULL /* "X4LREGIN" */
/* The Linux gate (linux/gate_region.h) defines these for its executable, and its own pins. */
#ifndef REGION_RNG_SLOT
#define REGION_RNG_SLOT 0x2b2c270u          /* U::Region's Move slot */
#define REGION_RNG_MOVE X4_RVA_REGION_MOVE           /* U::Region::Move */
#define REGION_RNG_MOVE_LENGTH 477u
#define REGION_RNG_FIELD_VTABLE X4_RVA_DAMAGE_FIELD_VTABLE  /* U::Regions::DamageField::vftable */
#define REGION_RNG_FIELD_SLOT 0x2c4b330u    /* its per-frame update slot */
#define REGION_RNG_FIELD_UPDATE 0xee16a0u
#define REGION_RNG_FIELD_UPDATE_LENGTH 940u
#define REGION_RNG_FIELDS X4_OFF_REGION_FIELDS            /* Region field vector begin/end */
#endif
#define REGION_RNG_LAST X4_OFF_DAMAGE_FIELD_LAST_PASS_TIME             /* DamageField last pass time */
#define REGION_RNG_DUE X4_OFF_DAMAGE_FIELD_NEXT_PASS_TIME              /* DamageField next pass time */
#define REGION_RNG_FIELD_CAP 8u
#define REGION_RNG_FIELD_MAX 256u
#define REGION_RNG_TABLE 1024u
#define REGION_RNG_PROBES 128u
#define REGION_RNG_RING 4096u
enum {
    REGION_RNG_OBSERVE = 0,
    REGION_RNG_KEY = 1
};
typedef void (*region_rng_fn)(void *);

/* ---- Records and state ---- */

/* One region's Moves in the current tick (the ordinal table). */
typedef struct {
    uint64_t saved;
    uint32_t count, epoch;
} region_rng_slot_t;

/* A DamageField of a region: its place in the vector and its last and due times as double bits. */
typedef struct {
    uintptr_t field;
    uint64_t last, due;
    unsigned index;
} region_rng_field_t;

/* One row per DamageField pass. */
typedef struct {
    uint64_t tick, region, ordinal, key, word, exit, last, due, prior;
    uint32_t draws, field;
    uint8_t seeded, mapped;
} region_rng_row_t;

/* The sums of one tick, compared between clients in the status row. */
typedef struct {
    uint64_t tick, calls, keyed, passes, draws, keyset, dueset;
    uint32_t open;
} region_rng_tally;

/* The field walk's memo (region_rng.h "Field walk and memo"). */
#define REGION_RNG_MEMO 4096u
typedef struct {
    const unsigned char *self;
    uintptr_t begin;
    uint64_t hash;
    uint32_t n, found, overflow;
    uint16_t index[REGION_RNG_FIELD_CAP];
} region_rng_memo_t;
