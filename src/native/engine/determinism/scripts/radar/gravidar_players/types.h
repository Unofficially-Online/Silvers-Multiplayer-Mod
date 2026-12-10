/* Gravidar players, part: Run's sites and their original bytes, the pass list's layout (read by the stubs)
 * and gravidar_turn.h's restore (included first by gravidar_players.h, and by rust.h when it is Rust). */

/* ---- Run's sites ---- */

#define GPLAY_RUN X4_RVA_GRAVIDAR_RUN
#define GPLAY_RUN_SIZE 4686u
#define GPLAY_RUN_SHA "7fdbcc2998badaec41dea9b363938be23b24be94c881eb74c203cfd899be342c"
#define GPLAY_BLOCK 0x10aef3au /* the player's entry: mov rdx,[r12+0x68d0] .. */
#define GPLAY_MORE 0x10aefd5u /* after it, ecx = 1: mov rax,0xcccccccccccccccd (10 bytes) */
#define GPLAY_MORE_SIZE 10u
#define GPLAY_TURN 0x10af001u /* the turn's loop: cmp r15,[r12+0x68d0] (8 bytes); je GPLAY_NEXT (6) */
#define GPLAY_TURN_SIZE 14u
#define GPLAY_NEXT 0x10af101u
/* the worker's sector records {begin, end}, 0x20 bytes, [0] the sector */
#define GPLAY_W_LIST X4_OFF_GRAVIDAR_SECTOR_LIST
#define GPLAY_W_ENTRY X4_OFF_GRAVIDAR_PLAYER_SECTOR_INDEX
#define GPLAY_MAX 32u
#define GPLAY_STUB_TURN 0x80u
#define GPLAY_CODE 0x100u

/* The pass's list: written by the MoveWorker, read by X4's radar thread through the stubs (layout fixed by
 * them). */
typedef struct {
    volatile uint32_t count, pos;
    uint64_t own, index[GPLAY_MAX];
} gplay_table;
static const struct {
    uint32_t rva, size;
} gplay_sites[2] = {{GPLAY_MORE, GPLAY_MORE_SIZE}, {GPLAY_TURN, GPLAY_TURN_SIZE}};
static const unsigned char gplay_expect_more[GPLAY_MORE_SIZE] = {0x48, 0xb8, 0xcd, 0xcc, 0xcc,
                                                                 0xcc, 0xcc, 0xcc, 0xcc, 0xcc};
static const unsigned char gplay_expect_turn[10] = {0x4d, 0x3b, 0xbc, 0x24, 0xd0,
                                                    0x68, 0x00, 0x00, 0x0f, 0x84};
static void gturn_restore(void); /* determinism/scripts/radar/gravidar_turn.h */
