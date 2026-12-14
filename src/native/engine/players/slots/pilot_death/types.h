/* Pilot death, part: the numbers X4 and the parts share, the slot states and one slot's death record
 * (types and numbers only; both builds). */

#define PDEATH_STOP_REASON 163u
#define PDEATH_LIFECYCLE 0xd3u /* Component+0xd3: 1 dying, 2 dead (KillRecursive) */
#define PDEATH_SEAT_LAG 15u /* past the identity's FOLD_LAG (10): the MD answer is back by then */
#define PDEATH_GAME_OVER 0x5c3660u
#define PDEATH_GAME_OVER_CALL 0x70498au /* in U::Player::vfunc9 */
#define PDEATH_STUB 0x80u /* on the slots' near page, after the presentation's */
#define PDEATH_PLAYER_KILLED_SLOT 9u
#define PDEATH_SUIT_LAG 5u /* the MD answer came in MD's own frame in the respawn runs */
#define PDEATH_KILL_SLOT (0x1548u / 8u) /* component vtable: Kill */
#define PDEATH_KILL_REMOVED 13u /* what vfunc76 kills the player's old suit with */
enum {
    PDEATH_ALIVE,
    PDEATH_DEAD,
    PDEATH_CREATING
};
/* One slot's death state: written by the pass, and by the probe's calls for suit, ship and range (both on
 * X4's UI thread). */
typedef struct {
    unsigned state, deaths, respawns;
    uint64_t dead_tick, create_tick, seat_tick, ship, suit_tick, suit;
    int in_suit;
    int lost;
    unsigned losses; /* the ship went while the slot was off its seat (an asset's loss, not a death) */
    unsigned out; /* through the airlock: 1 leaving (the suit asked for), 2 in its suit */
    uint64_t home; /* ...the ship it left */
    unsigned ask, ranged; /* ask: unused since X4's dock handlers run; ranged: range holds a distance */
    double range; /* in its suit: the probe's distance to the home ship */
    uint64_t dock_tick; /* in its suit: its last dock key or dock request, given to X4's handler */
    unsigned arrive;
    unsigned char *arrive_room; /* in its suit: X4 asked to put its player into a ship (this room, or none) */
} pdeath_slot;
/* The last kill of a slot's ship as X4's KillEvent named it (the cause's part; the chat's death lines). */
typedef struct {
    uint64_t tick, ship, killer;
    unsigned method, count;
} pdeath_cause_t;

/* The suit map and the list the probe asks for. */
#define PSUIT_WARES 32u
#define PSUIT_ID 64u
typedef struct {
    unsigned char storage[0x20];
    uint64_t capacity, count;
} psuit_map; /* X4's ware map, as the eject keeps L1 */
typedef struct {
    const void *ware;
    uint32_t count;
    char id[PSUIT_ID];
} psuit_ware;
typedef struct {
    unsigned n;
    const char *why;
    char macro[PSUIT_ID];
    psuit_ware w[PSUIT_WARES];
} psuit_list;
