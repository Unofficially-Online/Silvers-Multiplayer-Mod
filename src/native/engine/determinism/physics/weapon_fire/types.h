/* Weapon fire, part: the numbers and types tests and neighbours use (outside the Rust switch). */

#define WFIRE_DOMAIN 0x5746495245534854ULL /* "WFIRESHT" */
#ifndef WFIRE_OWN_PLATFORM
#define WFIRE_FN 0x8185b0u
#define WFIRE_ENTRIES 2u
#endif
#define WFIRE_STOP_REASON 132u /* 131 is the command order module's */
#define WFIRE_ORDINALS 4096u
#ifndef WFIRE_OWN_PLATFORM
/* U::Weapon, U::Turret slot 998 */
static const unsigned wfire_entries[WFIRE_ENTRIES] = {0x2b6a1a8u, 0x2b70840u};
typedef double (*wfire_fn)(void *, void *, void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                           uint64_t, uint64_t, uint64_t);
#endif
/* One weapon's call ordinal in a tick (open addressing by the weapon's key). */
typedef struct {
    uint64_t key, tick, count;
} wfire_ordinal_t;
/* The frame's first keyed shots in the order they ran (the weapon's portable key, the shot index), for the
 * status: two clients' rows of a tick name the weapon that shot on one of them only. */
#define WFIRE_FRAME_SHOTS 16u
typedef struct {
    uint64_t key, shot;
} wfire_shot_t;
/* WFIRE_NO_SHOT is X4's own answer for a shot not made; the held shot writes its time at WFIRE_LASTSHOT. */
#define WFIRE_NO_SHOT (-1.0)
#define WFIRE_LASTSHOT X4_OFF_WEAPON_LAST_SHOT_TIME
