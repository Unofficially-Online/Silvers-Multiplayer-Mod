/* Render shots, part: the X4 facts and tuning, the modes and the record of a sampled shot; it
 * defines no variable and no function. */

/* ---- X4 facts and tuning ---- */

#define RSHOT_STOP_REASON 231u
#define RSHOT_VTABLE 0x2c42ac8u          /* U::Bullet */
#define RSHOT_RENDER_SLOT 0x15a8u        /* vfunc693: Positional's render queue 0x751770 */
#define RSHOT_RENDER 0x751770u
#define RSHOT_SHOOTER 0x2a0u             /* the weapon that fired it */
#define RSHOT_PARENT 0x70u
#define RSHOT_REGISTRY 0x6cf1500u        /* *: the component registry (Find 0xced70) */
#define RSHOT_REGISTRY_BLOCKS 0x58u
#define RSHOT_NOTES 8192u
#define RSHOT_ITEMS 2048u
#define RSHOT_HASH_BITS 13u
#define RSHOT_HASH (1u << RSHOT_HASH_BITS)
#define RSHOT_GAP 4u /* steps between two samples of a bullet that still give its motion */
#define RSHOT_TAU 0.15 /* s: how fast an own shot's lead fades */
#define RSHOT_PROBE_M 5.0
#define RSHOT_BEND_NEAR 100.0 /* m: a shot that passes the own ship this near is bent by the whole lead ... */
#define RSHOT_BEND_FAR 400.0 /* ... and none from here on */
#define RSHOT_BEND_LEAD 300.0 /* m: a lead up to this is bent to ... */
#define RSHOT_BEND_LEAD_MAX 400.0 /* ... and none from here on */
enum {
    RSHOT_OFF,
    RSHOT_LEAD,
    RSHOT_MOTION,
    RSHOT_PROBE
};
typedef struct {
    unsigned char *object, *block, *zone;
    uint64_t id, tick, first; /* zone: its cached parent at the sample */
    float pose[16];
    double dp[3], w[3];
    unsigned own; /* 1..PILOT_SLOTS: fired by that slot's ship; 0 */
    unsigned char motion, snap, aimed, seen; /* seen: still there a step later; aimed: 'to' was asked for */
    unsigned short from, to;
    uint64_t from_id,
            to_id; /* ships drawn ahead (render_ahead.h): whose shot it is, whom it passes closest */
} rshot_item;
