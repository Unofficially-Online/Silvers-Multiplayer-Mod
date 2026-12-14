/* Character play, part: the X4 facts, the constants and the types; it defines no variable and no
 * function. */

/* ---- X4 code, the modes and the play's row ---- */

#define CPLAY_OBJECT 0x31bf8d0u
#define CPLAY_VTABLE 0x2c90ac8u
#define CPLAY_SLOT (CPLAY_VTABLE + 17u * 8u) /* 0x2c90b50 */
#define CPLAY_PLAY 0x129fc80u
#define CPLAY_LOOKUP 0xe68970u
#define CPLAY_START 0x12a4ab0u
#define CPLAY_QUEUED 0x12a4d20u
#define CPLAY_DOMAIN 0x58344c4348415231ULL /* "X4LCHAR1" */
#define CPLAY_WAIT_MS 5000u
#define CPLAY_STOP_REASON 188u
#define CPLAY_RING 4096u
#define CPLAY_PAIRS 256u
enum {
    CPLAY_OFF,
    CPLAY_OBSERVE,
    CPLAY_SYNC
};
enum {
    CPLAY_ABSENT = 0,
    CPLAY_RESIDENT = 1,
    CPLAY_INVALID = 2
};
/* Slot 17: this, character, motion and nine more (bytes, a float and two doubles on the stack), passed on bit
 * for bit. */
typedef uint64_t (*cplay_fn)(void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                             uint64_t, uint64_t, uint64_t, uint64_t);
typedef struct {
    uint64_t a[9];
} cplay_args;
typedef struct {
    uint64_t tick, character, motion, caller, seed, exit;
    uint32_t ordinal, pair, draws, load_us;
    uint8_t before[2], loaded[2], result, mode;
    int8_t level;
    uint8_t scope;
    uint32_t from[6];
    uint64_t npc;
} cplay_row;

/* ---- The near rule: the activation entry ---- */

#define CPLAY_LEVEL_NONE (-1)
#define CPLAY_LEVEL_PLAYER 12
#define CPLAY_ACTIVATE 0x6bf470u
#define CPLAY_NPC_VTABLE 0x2b38a48u
#define CPLAY_ACTIVATE_SLOT 0x1358u
typedef uint64_t (*cplay_activate_fn)(void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                      uint64_t);

/* ---- No loads and keep-alive ---- */

#define CPLAY_NOLOAD_KEYS 2048u
#define CPLAY_KEEP 128u
#define CPLAY_KEEP_TICKS 30u
#define CPLAY_GET_ASSET 0x14bab90u
typedef uint64_t (*cplay_get_fn)(void *, uint64_t, uint32_t, uint32_t);

/* ---- The instance lookup (slot 15) ---- */

#define CPLAY_LOOKUP_SLOT (CPLAY_VTABLE + 15u * 8u)
typedef void *(*cplay_lookup_fn)(void *self, void **out, uint64_t key, uint64_t a4, uint64_t a5, uint64_t a6);

/* ---- The looks' draws apart (slot 18 and the idle draw) ---- */

#define CPLAY_OVERLAY 0x12a0290u /* slot 18: an animation beside the body's own */
#define CPLAY_OVERLAY_SLOT (CPLAY_VTABLE + 18u * 8u)
#define CPLAY_IDLE_BLOCK 0x3826feu /* ...call 0x14de000; ...mov [state+0x160], the next time */
#define CPLAY_IDLE_BLOCK_SIZE 0x3du
#define CPLAY_IDLE_BLOCK_SHA "d958a52e61c635a6d8bdd438f2b4201a1f92df4d5bb9df45296ecd03fd64b097"
#define CPLAY_IDLE_SITE 0x382716u /* call 0x14de000 */
#define CPLAY_IDLE_DRAW 0x14de000u /* double(double mean): an exponential draw from TLS+0x318 */
#define CPLAY_APART_DOMAIN 0x58344c4c4f4f4b53ULL /* "X4LLOOKS" */
typedef uint64_t (*cplay_overlay_fn)(void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                     uint64_t, uint64_t);
typedef double (*cplay_idle_fn)(double);
