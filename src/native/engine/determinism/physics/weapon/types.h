/* Weapon entries, fixture capacity and the record shared with bullet creation. */

#define WEAPON_ENTRY 0x2b69788u
#define WEAPON_MOVE X4_RVA_WEAPON_MOVE
#define WEAPON_SLOTS 32u
static const unsigned weapon_entries[2] = {WEAPON_ENTRY, 0x2b03e98u};
static const unsigned weapon_vtables[2] = {X4_RVA_WEAPON_VTABLE, X4_RVA_MISSILE_LAUNCHER_VTABLE};
typedef void (*weapon_fn)(void *);
typedef struct {
    void *object;
    uint64_t id, tick, calls, rng_before, rng_after, spawns;
} weapon_sample;
