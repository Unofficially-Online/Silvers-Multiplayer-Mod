/* UI faction, part: the module's types and constants (no variable, no function). */

/* ---- Records on the wire: limits and tokens ---- */

/* UIFAC_OP_PART, a Lua-run op, is defined in presentation/ui/replay/ui_replay.h. */
#define UIFAC_PART_HEAD 3u /* seq, index, count */
/* a part is an event the queue takes (presentation/ui/replay/ui_replay.h) */
#define UIFAC_PART_DATA (UIREP_EVENT_FIT - UIFAC_PART_HEAD)
#define UIFAC_PARTS_MAX 24u
#define UIFAC_RECORD_MAX (UIFAC_PARTS_MAX * UIFAC_PART_DATA)
#define UIFAC_STRING_MAX 254u /* 0xff tags NULL */
#define UIFAC_STR_NULL 0xffu
#define UIFAC_ARRAY_MAX 255u
#define UIFAC_ARGS 6u
#define UIFAC_TOKEN 0x7f000000u
#define UIFAC_TOKEN_MASK 0xff000000u
#define UIFAC_TOKENS 256u
#define UIFAC_RING 32u
#define UIFAC_TREE_MAX 8192u
#define UIFAC_DEPTH_MAX 96u

/* ---- The rule managers and the player entity ---- */

enum {
    UIFAC_K_NONE = 0,
    UIFAC_K_BLACKLIST,
    UIFAC_K_FIGHT,
    UIFAC_K_TRADE,
    UIFAC_KINDS
};
#define UIFAC_M_HEADER 0x10u
#define UIFAC_M_ROOT 0x18u
#define UIFAC_M_LEFTMOST 0x30u
#define UIFAC_M_SIZE 0x38u
#define UIFAC_N_LEFT 0x8u
#define UIFAC_N_RIGHT 0x10u
#define UIFAC_N_KEY 0x20u
#define UIFAC_N_VALUE 0x28u
/* Notification types share the rule tree layout, with the two flags in a separate allocation. */
#define UIFAC_NOTIFY 0x6cf1790u
#define UIFAC_NOTIFY_FLAGS 0xf0u
/* The player entity's settings, where X4's setters write them on the universe's player. */
#define UIFAC_GAME X4_RVA_UNIVERSE_INSTANCE
#define UIFAC_GAME_PLAYER X4_OFF_UNIVERSE_PLAYER
#define UIFAC_E_SHIPS_WAIT 0x8a6b4u
#define UIFAC_E_TAXI_WAITS 0x8a6b5u
#define UIFAC_E_LOOP_RESERVE 0x8a720u
#define UIFAC_E_LOADOUT 0x8a6a8u

/* ---- Claims ---- */

enum {
    UIFAC_RET_VOID = 0,
    UIFAC_RET_BOOL,
    UIFAC_RET_ID
};
enum {
    UIFAC_PRED_VOID = 0,
    UIFAC_PRED_TRUE,
    UIFAC_PRED_TOKEN
};
/* Argument specs, one letter per C argument:
 *   I  a component; the subject when `subject` names it
 *   r  a rule ID of the claim's kind (int32; a token, -1 or 0 pass as they are)
 *   s  a string;  F  a faction ID string ("player" = the slot's faction)
 *   b  a bool;  i  an int32;  f  a float (in xmm(i), from the fifth argument on in its stack slot)
 *   d  a double on the stack
 *   B  BlacklistInfo2*;  G  FightRuleInfo*;  T  TradeRuleInfo*;  L  UILogo*
 *   O  SupplyOverride*, with its count next (n)
 * A struct the stock prototype takes by value arrives by pointer, as Win64 passes one over 8 bytes. */
typedef struct {
    const char *name, *spec;
    unsigned char ret, pred, kind, entity;
    signed char subject;
} uifac_claim;
#define UIFAC_CLAIMS (sizeof(uifac_claims) / sizeof(*uifac_claims))

/* ---- The stock struct layouts ---- */

typedef struct {
    uint32_t id;
    const char *type, *name;
    unsigned char usemacrowhitelist;
    uint32_t nummacros;
    const char **macros;
    unsigned char usefactionwhitelist;
    uint32_t numfactions;
    const char **factions;
    const char *relation;
    unsigned char hazardous;
} uifac_blacklist;
typedef struct {
    const char *faction, *civilian, *military;
} uifac_fsetting;
typedef struct {
    int32_t id;
    const char *name;
    uint32_t numfactions;
    uifac_fsetting *factions;
} uifac_fightrule;
typedef struct {
    uint32_t id;
    const char *name;
    uint32_t numfactions;
    const char **factions;
    unsigned char iswhitelist;
} uifac_traderule;
typedef struct {
    const char *file, *icon;
    unsigned char ispersonal;
} uifac_logo;
typedef struct {
    const char *macro;
    int32_t amount;
} uifac_supply;

/* ---- Pins ---- */

typedef struct {
    unsigned rva, size;
    const char *sha;
} uifac_pin;
#define UIFAC_PIN_COUNT (sizeof(uifac_pin_table) / sizeof(*uifac_pin_table))

/* ---- State ---- */

typedef uint64_t (*uifac_call_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
/* This client's capture refusals, read and emptied by gate.ui_faction_refusals(). */
typedef struct {
    uint64_t tick;
    const char *what, *why;
} uifac_refusal;

/* ---- Tokens: what a create answered the menu, and X4's ID for it (every client the same) ---- */

typedef struct {
    uint32_t token;
    int32_t id;
    unsigned char kind;
} uifac_mapping;

/* ---- Capture: the guard's hook, a local phase of this client's UI ---- */

typedef struct {
    unsigned char *b;
    unsigned n, cap;
    const char *why;
} uifac_writer;

/* ---- The wire: every client ---- */

/* Reading a record: the walk (run 0) checks it whole without touching the world. The run (run 1) builds
 * the arguments in the arena: strings NUL-terminated, "player" in a faction list as `self`. */
typedef struct {
    const unsigned char *b;
    unsigned n, at;
    const char *why;
    int run;
    const char *self;
} uifac_reader;
/* One record of slot k as it reassembles: the probe's frame, every client, in the slot's order. */
enum {
    UIFAC_RX_IDLE = 0,
    UIFAC_RX_PARTS,
    UIFAC_RX_READY
};
typedef struct {
    unsigned char state, seq, count, next;
    unsigned length, claim;
    int subject_at;
    uint32_t token;
    unsigned char buf[UIFAC_RECORD_MAX];
} uifac_rx;
