/* Pilot native, types and constants (no variable, no function): X4's globals and functions it uses, the kinds
 * of input, the types of its tables, the modes, the InputMapping node, the in-place access macros. */

/* ---- Stop reason, X4's globals and functions ---- */

#define PNAT_STOP_REASON 113u
#define PNAT_FLIGHT 0x2f4b828u /* flight control */
#define PNAT_CONTEXTS 0x2f4b829u /* PlayerController input contexts requested */
#define PNAT_COUNTER 0x2f4b7e4u /* control deactivation count */
#define PNAT_AUTOPILOT 0x2f4b7d8u
#define PNAT_HIGHWAY 0x6b661d0u
/* game option: vfunc33's Agent branch zeroes the setpoint every update */
#define PNAT_STOP_IN_MENU 0x2f4b9bfu
#define PNAT_THROTTLE_LOCK 0x38f4c31u
#define PNAT_INPUT 0x6cf1560u
#define PNAT_OPTIONS 0x6cf1520u
#define PNAT_CONFIG 0x6cf1538u
#define PNAT_UNIVERSE 0x3d198f8u
#define PNAT_UNIVERSE_NONE 0x3d196d8u
#define PNAT_CONTROLLER_KEY 0x3d196f0u
#define PNAT_PERSISTENT_NAME 0x2a6c098u /* "persistentmousesteering" */
#define PNAT_LEAD 0x2cbe7e8u /* double 0.5 */
#define PNAT_STEER_SAVED 0x38f4db6u
#define PNAT_DIRECT_SAVED 0x38f4db5u
#define PNAT_TIMERS 0x2f4b800u /* five doubles */
#define PNAT_SETPOINT 0x2f4b75cu
#define PNAT_AXIS_LAST 0x2f4b770u
#define PNAT_HOLD 0x2f4b778u
#define PNAT_BASE_SETPOINT 0x2f4b780u
#define PNAT_FULL_STOP 0x2f4b7d0u
#define PNAT_KEY_ACCEL 0x2f4b7fau
#define PNAT_KEY_DECEL 0x2f4b7fbu
#define PNAT_KEY_REVERSE 0x2f4b7fdu
#define PNAT_VTABLE 0x2c39488u
#define PNAT_AUTHORITY_RVA 0xd8dd50u
#define PNAT_CURSOR_RVA 0xd88a10u
#define PNAT_CURSOR_RESUME 0xd88a22u
#define PNAT_SPACE_RVA 0xd88710u
#define PNAT_ACTION_HANDLER 0xd86c80u
#define PNAT_STATE_HANDLER 0xd870b0u
#define PNAT_RANGE_HANDLER 0xd87f70u
#define PNAT_LINEAR 0x6db0u /* controller solver sub-objects */
#define PNAT_ANGULAR 0x13080u

/* ---- Ids refused while live ---- */

enum {
    PNAT_ACTION = 0,
    PNAT_STATE = 1,
    PNAT_RANGE = 2,
    PNAT_KINDS = 3
};
typedef struct {
    unsigned char kind;
    unsigned short id;
    const char *name;
} pnat_id;
#define PNAT_BLOCKED_COUNT (sizeof(pnat_blocked_ids) / sizeof(*pnat_blocked_ids))

/* ---- Types ---- */

typedef struct {
    void (*refresh)(char); /* d9cc30 */
    void *(*controller)(void *); /* 9fc550 */
    unsigned char (*option)(void *, const char *, unsigned char); /* 1265960 */
    void (*steer_mode)(void *, char); /* dd030 */
    void (*steer_direct)(void *, char); /* dd080 */
    void (*steer_reset)(void *, char); /* ddb60 */
    void (*throttle)(float, char, char, char); /* d88fe0 */
    void (*match_reset)(void); /* d97b50 */
    void (*state_handler)(int, unsigned char); /* d870b0 */
    void (*range_handler)(int, float); /* d87f70 */
    void (*space_original)(int, unsigned char); /* d88710 */
    void (*cursor_original)(void *); /* trampoline into d88a10 */
    int (*time)(double *); /* game time of this thread (TLS +0x300) */
} pnat_fns;
typedef struct {
    unsigned rva;
    void *target;
    unsigned char expected[16];
    unsigned __int128 original, patched;
    int installed;
} pnat_patch;
typedef struct {
    uint64_t tick;
    unsigned kind, id;
    int value;
} pnat_refusal;
#define PNAT_REFUSAL_RING 64u
#define PNAT_SLOTS_ROUTED 3u
#define PNAT_PATCH_COUNT (sizeof(pnat_patches) / sizeof(*pnat_patches))
enum {
    PNAT_MODE_NATIVE = 1,
    PNAT_MODE_STOCK = 2
};

/* A node of X4's InputMapping multimap, a red-black tree whose header's left is the root. */
typedef struct pnat_node {
    struct pnat_node *parent, *left, *right;
    int color, spare, key, spare2;
    void *handler;
} pnat_node;

/* X4's byte and float globals, read and written in place. */
#define PNAT_U8(rva) ((volatile unsigned char *)(X4B(pnat_base, (rva))))
#define PNAT_F32(rva) ((volatile float *)(X4B(pnat_base, (rva))))
