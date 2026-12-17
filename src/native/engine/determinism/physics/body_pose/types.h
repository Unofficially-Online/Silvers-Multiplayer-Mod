/* Body pose, part: the module's types and constants; it defines no variable and no function.
 * Included first by body_pose.h. */

/* ---- Sites and pins ---- */

#define BPOSE_CREATE X4_RVA_DESTRUCTIBLE_CREATE_BODY        /* U::Destructible::CreateBody */
#define BPOSE_CREATE_SIZE 0x45au
#define BPOSE_CREATE_SHA "0bb67cf7e7bcb025d298191a4afef4d16004f33a30ab31b7f0b7dc99225f76dc"
#define BPOSE_SITE 0x51b975u          /* call 0x3dde10(component, m, space, 0): the view-cache branch */
#define BPOSE_GREET 0x6c5690u         /* an NPC's greeting test (from NPC::Move 0x6bc6f9) */
#define BPOSE_GREET_HEAD_SIZE 0x78u   /* its head through the first test (cmp byte [rax+0x371],0) */
#define BPOSE_GREET_HEAD_SHA "76178635458e8ed88717e99ee08a4d402439312a9c2f34beb4779951e5bb7ab9"
#define BPOSE_GREET_SITE 0x6c579du    /* call 0x3dde10(player, m, npc, 0): the player in the NPC's frame */
#define BPOSE_GREET_CALL 0x6c5793u    /* xor r9d,r9d; mov r8,r15; lea rdx,[rbp]; call 0x3dde10; ... */
#define BPOSE_GREET_CALL_SIZE 0x20u
#define BPOSE_GREET_CALL_SHA "31f26726a773b9b8fb655babed9dc49091cc2915d7756f3d7f1d543415dc5b96"
/* call 0x3dde10(other, m, npc, 0): another NPC of the room in this NPC's frame */
#define BPOSE_NPC_SITE 0x6c5c90u
/* xor r9d,r9d; mov r8,r15; lea rdx,[rbp-0x70]; mov rcx,rdi; call 0x3dde10; ... */
#define BPOSE_NPC_CALL 0x6c5c83u
#define BPOSE_NPC_CALL_SIZE 0x20u
#define BPOSE_NPC_CALL_SHA "1d7a38b2d44b6a1c25bacd6f1fcda10174f9d3719cbd4eb287f9d8847cb0bfe0"
#define BPOSE_ACTIVE 0x6c5c40u        /* the view word test's bytes after its opcode (0x6c5c3f: f7) */
#define BPOSE_ACTIVE_SIZE 10u
#define BPOSE_LIVE_ACTIVE 0xd1u       /* the byte the publish copies into the view word's 0x10000 */
/* Pathing's two view word tests (native_gate_body_pose_refs): the bytes after each test's opcode (f7), the
 * reference setter's, then the target check's (the two RVAs below). */
#define BPOSE_REFS_SET X4_RVA_NAVIGATION_AGENT_SET_REFERENCE_VIEW_WORD_TEST
#define BPOSE_REFS_CHECK X4_RVA_NAVIGATION_AGENT_CHECK_PATH_TARGETS_VIEW_WORD_TEST
#define BPOSE_REFS 2u
#define BPOSE_REFS_SIZE 10u           /* the bytes after the test's opcode f7 */
#define BPOSE_VIEW_WORD 0x11cu        /* object+0xe0+bank*0x80+0x3c */
#define BPOSE_VIEW_MOVEWORKER 0x38f4ee0u  /* the MoveWorker's bank index (TLS+0x314 set) */
#define BPOSE_VIEW_FRAME X4_RVA_COMPONENT_VIEW_CACHE_INDEX   /* g_ComponentViewCacheIndex (other threads) */
#define BPOSE_NEAR 10.0f /* a greeting site's call within this many metres (either answer) gets a row */
#define BPOSE_MINING_SITE 0x6e6e3fu
#define BPOSE_MINING_CALL 0x6e6e2eu
#define BPOSE_MINING_CALL_SIZE 0x16u
#define BPOSE_MINING_CALL_SHA "3f591e277b302b9dd5665a89dde632a8d663e0ab1e7a5da1869d1a2a907267a3"
#define BPOSE_MINING_PICK 0x36eb76u
#define BPOSE_MINING_PICK_SIZE 0x1bu
#define BPOSE_MINING_PICK_SHA "f7d0b74f5d0674392b22314a3de4a40a5d4f3eb1b67a0bdac8893dca430a1318"
#define BPOSE_SITES 4u
enum {
    BPOSE_SITE_CREATE = 0,
    BPOSE_SITE_GREET = 1,
    BPOSE_SITE_NPC = 2,
    BPOSE_SITE_MINING = 3
};

/* ---- Modes and rows ---- */

#define BPOSE_TLS_INIT 0x10u
#define BPOSE_TLS_TIME 0x300u
#define BPOSE_RING 4096u
#define BPOSE_ROWS_PER_TICK 256u
#define BPOSE_STOP_REASON 181u /* 180 path transforms */
enum {
    BPOSE_OFF,
    BPOSE_SIM,
    BPOSE_OBSERVE
};
enum {
    BPOSE_ROW_SIM,
    BPOSE_ROW_OBSERVE,
    BPOSE_ROW_OTHER,
    BPOSE_ROW_NEAR
};
typedef struct {
    volatile LONG64 ready;
    uint64_t tick;
    unsigned kind, site;
    ptf_ref_t a, b;
    uint32_t ctrl_vt;
    double time;
    float sim[16], native[16];
} bpose_row_t;
