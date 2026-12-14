/* Turret assist, part: the X4 numbers, the function types and the table of X4 functions (no variable, no
 * function). */

/* ---- X4 code ---- */

#define TAST_STOP_REASON 239u
#define TAST_SITE 0x4ef43fu /* the weapon-mode update 0x4ef380: call 0x9fccd0, mode 13's target */
#define TAST_PLAYER_TARGET 0x9fccd0u /* X4's player's soft target (rcx unused, out in rdx) */
#define TAST_FIND 0xced70u /* the component registry's find (map, ID, 4) */
#define TAST_MAP 0x6cf1500u /* the UniverseID map */
#define TAST_SOFT_TARGET 0x6dd0u /* Player: the soft target's UniverseID */
#define TAST_PARENT 0x70u
#define TAST_DEPTH 4u /* turret -> its slot / group -> ... -> the ship */
#define TAST_PAGE 0x1000u
typedef void **(*tast_out_fn)(void *, void **);
typedef void *(*tast_find_fn)(void *, uint64_t, unsigned);

typedef struct {
    tast_out_fn target;
    tast_find_fn find;
} tast_functions;

/* X4's code the rule stands on: pinned at arming (the C module) and by the tests (both builds). */
__attribute__((unused)) static const struct {
    unsigned rva, size;
    const char *sha;
} tast_pins_list[] = {
        /* rdi = the turret .. X4's call */
        {0x4ef3afu, 0xa2u, "93d13d41a8b1dac372630936cd2aa7c9dee43f9627f51b67db8aa84f0f3ccdc0"},
        {TAST_PLAYER_TARGET, 0x99u, "1daf4751819eede80b0fa50d5502a82ba2be53dc5fbf8763bf12b3da8683603f"}};
