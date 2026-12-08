/* Cover slots, part: X4's code it calls and reads, the readers' entries, the pins, and the state. */

#define PCOV_STOP_REASON 246u
#define PCOV_KEY_COVER 0x179 /* INPUT_ACTION_TOGGLE_COVER */
#define PCOV_KEY_STANCE 0x17d /* INPUT_ACTION_TOGGLE_STANCE */
#define PCOV_HANDLER 0x71bac0u /* U::Player's action handler: the stock handler both keys reach */
#define PCOV_CASES 0x71c29cu /* its two cases, restated below */
#define PCOV_CASES_SIZE 0x23cu
#define PCOV_CASES_SHA "a546a76491c795ac00ace7d0e02587483addf79d0de0eef34dc681c8aac9d58e"
#define PCOV_OCCUPIED 0x9f7a40u /* (unused, out): the universe player's occupied ship */
/* (player, ship): the faction of the player's cover ability table for the ship */
#define PCOV_ABILITY 0x741910u
#define PCOV_DEFAULTS 0x328f30u /* (macro): a ship's defaults: stances +0x1450 (vector), +0x1468 (wrap) */
#define PCOV_STANCE_CAN 0x7e2160u /* (ship): its stance cooldown is over */
#define PCOV_STANCE_SET 0x7e21b0u /* (ship, stance) */
#define PCOV_STANCE_OFF 0x7e2730u /* (ship): back to no stance */
#define PCOV_NOTICE 0x1257950u /* the input feedback (manager, action, state, 0x4d, data) */
#define PCOV_NOTICE_OWNER 0x6cf1890u
#define PCOV_NOTICE_DATA 0x31c0f60u
/* (macro) -> a controllable's defaults: +0x798 the player's cover allowed */
#define PCOV_CTRL_DEFAULTS 0x493ae0u
#define PCOV_COVERABLE_FN 0x44d0e0u /* Controllable slot 723 */
#define PCOV_UNIVERSE 0x3d198f8u /* +0x230: the player singleton */
/* the blackboard key of $x4ep1_player_cover_ability_cooldown (CanPlayerActivate...) */
#define PCOV_COOLDOWN_KEY 0x2f59b68u
#define PCOV_SLOT_HAS_COVER 705u /* Entity: +0x2c8 != 0 */
#define PCOV_SLOT_COVER 707u /* Entity: +0x2c8 */
#define PCOV_SLOT_SET_COVER 722u /* Object / Entity: (faction, notify) */
#define PCOV_SLOT_COVERABLE 723u /* Controllable */
#define PCOV_SLOT_IS_CLASS 572u /* Component +0x11e0 */
#define PCOV_PLAYER_LAST 0x8a780u /* U::Player: the last chosen cover faction */
#define PCOV_PLAYER_COVER 0x2c8u /* Entity: the cover owner */
#define PCOV_OBJECT_COVER 0x350u /* Object: the cover owner */
/* Entity: the blackboard tree's header (+8 its root; node: +8 left, +0x10 right,
                                               +0x20 key, +0x48 value: +0 type, 8 a time, +8 the double) */
#define PCOV_BLACKBOARD 0x330u
#define PCOV_SHIP_MACRO 0x60u
#define PCOV_SHIP_STANCE 0xbe8u
#define PCOV_DEF_STANCES 0x1450u
#define PCOV_DEF_STANCE_NONE 0x1468u
#define PCOV_CTRL_ALLOWED 0x798u
#define PCOV_CLASS_SHIP 0x75
#define PCOV_CLASS_CONTROLLABLE 0x70
#define PCOV_PAGE 0x1000u
#define PCOV_STRIDE 0x40u /* a reader's stub (+0) and trampoline (+0x20) */
#define PCOV_READS 4u
enum {
    PCOV_R_ABILITY = 0,
    PCOV_R_COVERABLE,
    PCOV_R_CAN,
    PCOV_R_COVER
};
/* The readers' entries: their first instructions (whole, moved to the trampoline; one RIP-relative
 * displacement at rip, relative to the end of the head), the function's pin. */
static const struct {
    const char *name;
    unsigned rva, size;
    const char *sha;
    unsigned char head[11];
    unsigned char length, rip;
} pcov_reads[PCOV_READS] = {
        // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    {"GetObjectCoverAbilityFaction",0x1a2370u,0xb9u,"47533d2b8d6d016f3b9baa79d2ec8f29b9fa7014df9ad1a3a8c1fc66e9970dbc",
     {0x48,0x89,0x5c,0x24,0x08,0x57},6,0},
    {"IsPlayerCoverable",0x1b3560u,0x7bu,"5e1a9914b71fffef57bf5152fce6e65e989e7eefdcab56cb9e5ece76fca88d19",
     {0x48,0x89,0x5c,0x24,0x08,0x57},6,0},
    {"CanPlayerActivateCoverAbility",0x177680u,0x86u,"9c4dcbfa34ac675533dfcc9020244f4ed14f8fe7a124e4a785d37e04cc13f452",
         // clang-format on
         {0x48, 0x83, 0xec, 0x38, 0x48, 0x8b, 0x05, 0x6d, 0x22, 0xba, 0x03},
         11,
         7},
        {"GetPlayerCoverFaction",
         0xb05dc0u,
         0x69u,
         "e570ee0fed455c95b62f6eebd13e7bb3b36240b7c34b86321b47f4a899db836c",
         {0x40, 0x53, 0x48, 0x83, 0xec, 0x20},
         6,
         0}};
static const struct {
    unsigned rva, size;
    const char *sha;
} pcov_pins[] = {
        {PCOV_HANDLER, 0xb77u, "a491b89effdc2077f03828adaa8efa6aad734413f50f833d5b0bbef6c1063698"},
        {PCOV_CASES, PCOV_CASES_SIZE, PCOV_CASES_SHA},
        {PCOV_OCCUPIED, 0xe9u, "8efce9c56d221e55412198e61584bd1e1085e0551a1ca36db0ccdb650afe2f0d"},
        {PCOV_ABILITY, 0x224u, "8e39e3858ee370ce2faa2c300df63f98f0e8363aaf2839675453cf0bf09c64c8"},
        {PCOV_DEFAULTS, 0xc1u, "a8ab768cb684798727ee8e517fce83e2ca8b06e0bde227fea205309d2568afa9"},
        {PCOV_STANCE_CAN, 0x49u, "cb34652d9ebf16495a037d27dadb1dff51ee101daed21be8f09117c51c299cbb"},
        {PCOV_STANCE_SET, 0x578u, "0871c414d1d7f8b13a11bfa3daca7eac493c08f76bd54fb00e58066531e12cb4"},
        {PCOV_STANCE_OFF, 0x3cu, "0c0b75b956b04ac67bfef46c08d644b5d10fe0665e60ebe57f47d205e3db85e9"},
        {PCOV_NOTICE, 0x4fu, "49413c6fba9dc915f92b1f477e5c72924d8f0d5ec6d4cff0c7e47aadf0090d65"},
        {PCOV_CTRL_DEFAULTS, 0xbbu, "04075af2d8fb37ca6fd4b3e57e72f946e2db185dbc70dfaa9a4b6d641bdca99d"},
        {PCOV_COVERABLE_FN, 0x6du, "e1a3eef54113ababad7a652d0d90949152cf2992c3c2b73b92bec11e53a214c9"}};
#define PCOV_PIN_COUNT (sizeof(pcov_pins) / sizeof(*pcov_pins))
typedef struct {
    void **(*occupied)(void *, void **);
    unsigned char *(*ability)(void *player, void *ship);
    unsigned char *(*defaults)(void *macro);
    unsigned char (*stance_can)(void *ship);
    void (*stance_set)(void *ship, void *stance);
    void (*stance_off)(void *ship);
    void (*notice)(void *owner, int action, int state, int kind, void *data);
    unsigned char *(*ctrl_defaults)(void *macro);
} pcov_fns;
static pcov_fns pcov_fn; /* X4's at the arming; tests set their own */
static unsigned char
        *pcov_base; /* the image, or a test region (the notice's owner and data, the singleton) */
static void
        *pcov_coverable_fn; /* Controllable slot 723 as X4 has it (the readers answer for P_k only then) */
static int pcov_armed, pcov_installed, pcov_pins_checked;
static const char *pcov_why = "-";
static unsigned char *pcov_page;
static unsigned char pcov_patched[PCOV_READS][5], pcov_on[PCOV_READS];
static void *pcov_original[PCOV_READS]; /* the trampolines (X4's functions); tests set their own */
static unsigned pcov_own_slot_test; /* tests: this client's own slot */
static unsigned char *(*pcov_view_test)(void); /* tests: the presentation's player */
static volatile LONG64 pcov_keys[2], pcov_key_slots[PILOT_SLOTS + 1], pcov_shown, pcov_held, pcov_none,
        pcov_faults, pcov_reads_slot[PCOV_READS], pcov_reads_stock[PCOV_READS];
static unsigned char
        pcov_last_state[PILOT_SLOTS +
                        1]; /* the notice state of each slot's last cover key (2 on, 0x14 off, 0x22 none) */
/* Each slot's last cover key as X4 left it: who the ship's pilot was (Ship slot 1072: P the slot's player, n
 * another entity, 0 nobody), then whether the ship and the player wear a cover (y/n). */
static char pcov_last_key[PILOT_SLOTS + 1][4];
#define PCOV_SLOT_PILOT 1072u /* Ship: the entity at its pilot post that controls it, else its aipilot */
