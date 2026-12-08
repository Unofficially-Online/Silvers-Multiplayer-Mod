/* Hit native: hits on a player's ship are decided by claims of its owner, alike on every client.
 * The gate takes over a bullet's nearest-hit ray cast. A keyed projectile's own hit on a slot ship is blanked
 * on every client. The ship's owner casts again from what its player sees and proposes the hit as a claim.
 * The agreed claims (hit_claims.h) run X4's own hit handler on every client, in the same order.
 * On in every session: native_gate_hit_claims = 'victim'. Hits on other ships stay X4's own.
 * History: docs/native/history/hit_native.md */

/* Entry points (callers in core/gate.c unless named).
 *   hitn_arm(policy)                Lua gate.hit_claims (determinism/physics/hit_native/hit_native_lua.h), UI thread, before loading
 *   hitn_cast(system, result, ...)  X4, through the stub at UpdateFlight's cast; acts on the UI thread only
 *   hitn_proposal(tick, ...)        Lua gate.hit_claims_proposal, slot 6: this client's hits section
 *   hitn_admit(slot, payload, ...)  Lua gate.hit_claims_admit, slot 6: every slot's section, every client
 *   hitn_resolve(tick, out, size)   Lua gate.hit_claims_resolve, slot 6: apply the claims due, HITS_1
 *   hitn_check()                    every gate tick: the call block and the stub unchanged, else stop 111
 *   hitn_restore()                  at the stop, before the claims' slot ships are released
 *   hitn_status(out, size)          Lua gate.hit_claims_status: the HIT_CLAIMS row
 *   hitn_apply_depth                presentation/ui/replay/ui_replay.h,
 *                                   determinism/navigation/nav_local_hold.h
 *   hitn_runtime_of(portable)       also players/slots/pilot_bomb.h */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_hit_claims   'victim' (default) | 'shooter' (also true) | 'first'; 'carry': Lua test carrier
 * Needs native_gate_pilot_inputs with native_gate_pilot_source = 'wire', native_gate_world_identities and
 * native_gate_bullet_cadence = 'every'. Refused while the combat DLL is loaded.
 * Stop 111 (HITN_STOP_REASON): the call block, the stub or its handler changed, or an injection unwound. */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/physics/hit_native/access.h      X4 reads: bullets, ships, their read banks, the game clock
 *   determinism/physics/hit_native/identities.h  projectile keys, the same on every client
 *   determinism/physics/hit_native/owner.h       the owner's view of its ship, claim geometry, claim queue
 *   determinism/physics/hit_native/cast.h        the cast wrapper: blanking and the owner's extra casts
 *   determinism/physics/hit_native/site.h        the patched call: pins, stub, install, check, restore, arm
 *   determinism/physics/hit_native/resolve.h     proposal, admission, the world for validation, resolution
 *   determinism/physics/hit_native/status.h      the HIT_CLAIMS status row
 * The Lua methods are determinism/physics/hit_native/hit_native_lua.h, which core/gate.c includes later. */

#include "determinism/physics/hit_claims.h"

/* ---- X4 sites and pins ---- */

#define HITN_SITE 0xd4fc61u
#define HITN_BLOCK 0xd4fc60u
#define HITN_CAST 0xbc4d0u
#define HITN_UPDATE X4_RVA_BULLET_UPDATE_FLIGHT
#define HITN_ONHIT 0xd50500u
#define HITN_CANCEL 0x99aa90u
#define HITN_DEFAULTS 0xe645b0u
#define HITN_KILL X4_RVA_COMPONENT_KILL
#define HITN_FIND X4_RVA_UNIVERSE_ID_MAP_FIND
#define HITN_MAP X4_RVA_UNIVERSE_ID_MAP
#define HITN_BULLET_VTABLE X4_RVA_BULLET_VTABLE
#define HITN_LINEAR_VTABLE X4_RVA_LINEAR_VELOCITY_CONTROLLER_VTABLE
#define HITN_NAV_VTABLE X4_RVA_NAVIGATION_CONTROLLER_VTABLE
#define HITN_PLAYER_VTABLE X4_RVA_PLAYER_CONTROLLER_VTABLE
#define HITN_KILL_SLOT 0x1548u
#define HITN_STOP_REASON 111u
#define HITN_TABLE 32768u         /* projectile identities, open addressing by runtime ID (hitn_lookup) */
#define HITN_PROBES 64u           /* slots a lookup looks at from its home */
#define HITN_ORDINALS 1024u       /* per-tick shooter ordinals */
#define HITN_EVICT_TICKS 1800u    /* identities older than 30 s may be reused */
#define HITN_PAGE 0x2000u         /* page 0 code (RX), page 1 data (RW) */
#define HITN_RADIUS_MM 1500000    /* claim point bound around the target */
#define HITN_RANGE 2000.0f        /* m: owner evaluation radius around its ship */
#define HITN_DEPTH 16u
static const unsigned char hitn_block_original[16] = {0xc8, 0xe8, 0x6a, 0xc8, 0x36, 0xff, 0xf3, 0x0f,
                                                      0x10, 0x45, 0x40, 0xbf, 0x10, 0x00, 0x00, 0x00};
/* the running build's bytes (x4/builds.h X4EXPECT; the macro names the array inside itself) */
#define hitn_block_original ((const unsigned char *)X4EXPECT(HITN_BLOCK, hitn_block_original, 16))
static const struct {
    unsigned rva, size;
    const char *sha;
} hitn_pins_list[] = {
        {HITN_BLOCK, 0x10u, "eb7b3b1ef0543dcef6643066be82e1f94ba2c25875acfa8a3b1a8f3fd833083c"},
        {HITN_UPDATE, 0x60u,
         "39ae065c42c7708e6dec09326157db9779e943116c83ed68668a854034718794"}, /* prologue; R14 = bullet */
        {HITN_CAST, 0x7cu, "04ec9321fcf84631fd64d5474383f9d77ac235c7388e2708cfab82cda04097c8"},
        {HITN_ONHIT, 0x179u, "69cefeeff88c8704648ce8e254bed3bcf3773c424a3fae596300360517110ad7"},
        {HITN_CANCEL, 0x84u, "395c5fb2eff06c142fc90e48fcc67d4bb26384cfe89886d88280f740d4fedb12"},
        {HITN_DEFAULTS, 0xc0u, "a9e422d6e9752bb78457efaab2b9b40da8a0ddf0132a5c77f6713e27168249dd"},
        {HITN_KILL, 0x87u, "2cae2b261a6065ebbfada548ae7e86f05ff2d82f09857665408d21c99ccc16d3"},
        {HITN_FIND, 0xb8u, "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36"}};

/* ---- Records and state, shared by the parts ---- */

/* The eleven stack slots a5..a15 of the cast, forwarded verbatim. */
typedef struct {
    uintptr_t a[11];
} hitn_cast_tail;
typedef uintptr_t (*hitn_cast_fn)(void *, void *, const float *, const float *, uintptr_t, uintptr_t,
                                  uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                                  uintptr_t, uintptr_t);
#define HITN_TAIL(t)                                                                                   \
    (t)->a[0], (t)->a[1], (t)->a[2], (t)->a[3], (t)->a[4], (t)->a[5], (t)->a[6], (t)->a[7], (t)->a[8], \
            (t)->a[9], (t)->a[10]
typedef void (*hitn_onhit_fn)(void *, void *, const float *, const float *, double);
typedef void (*hitn_cancel_fn)(void *, unsigned);
typedef void (*hitn_kill_fn)(void *, unsigned, void *, double);
typedef unsigned char *(*hitn_defaults_fn)(uintptr_t);
typedef void *(*hitn_find_fn)(void *, uint64_t, unsigned);
typedef struct {
    unsigned char *object;
    uint64_t runtime, key, shooter, tick;
    unsigned ordinal, flags, shooter_slot;
} hitn_projectile;
/* This client's slot ship as the casts of one tick see it (read once per tick). */
typedef struct {
    uint64_t tick;
    int valid, moved;
    unsigned char *own;
    float body[24];
    predict_pose display;
} hitn_owner_view;
static hitn_owner_view hitn_owner;
enum {
    HITN_KEYED = 1,
    HITN_BEAM = 2,
    HITN_PIERCE = 4,
    HITN_UNMAPPED = 8,
    HITN_CLAIMED = 16
}; /* CLAIMED: owner-local, never re-claimed */
typedef struct {
    uint64_t shooter;
    unsigned count;
} hitn_ordinal;
typedef struct {
    hit_claim claim;
    unsigned char *bullet;
    uint64_t observe;
} hitn_candidate;
static hitn_projectile hitn_table[HITN_TABLE];
static hitn_ordinal hitn_ordinals[HITN_ORDINALS];
static uint64_t hitn_ordinal_tick = UINT64_MAX;
/* This client's claims not yet proposed, oldest first: the multiplexer offers
 * each section a byte budget, so claims that do not fit wait for later ticks
 * (until their observe tick leaves the window). */
#define HITN_QUEUE 32u
static hitn_candidate hitn_queue[HITN_QUEUE];
static unsigned hitn_queue_count;
static uint64_t hitn_queue_expired;
static unsigned char *hitn_page;   /* the stub's page: its code, then the bullet's slot and the handler */
static unsigned char hitn_block_patched[16];
static int hitn_armed, hitn_installed, hitn_restored, hitn_policy, hitn_pins_checked;
static volatile LONG hitn_live;
static uint64_t hitn_casts, hitn_foreign, hitn_keyed, hitn_unkeyed, hitn_full, hitn_suppressed_in,
        hitn_native_out, hitn_eval_in, hitn_eval_out, hitn_claims_in, hitn_claims_out,
        hitn_candidates_dropped, hitn_proposals, hitn_admitted, hitn_admit_refused, hitn_resolved,
        hitn_applied, hitn_frames, hitn_receipt, hitn_last_tick;
static volatile LONG64 hitn_failures;
static const char *hitn_stage = "off";
/* Set while the claims' resolution runs: the simulation's work, though called on the UI thread in a local
 * phase. The UI replay's local phase is closed meanwhile, so the damage's calls run stock on every client. */
static volatile LONG hitn_apply_depth;
static uint64_t hitn_apply_stock;   /* UI replay hooks reached inside (uirep_local_phase) */
/* Test seams (NULL/0 = the engine): registry lookup, TLS game time, RNG word. */
static hitn_find_fn hitn_find_override;
static double hitn_now_override;
static volatile uint64_t *hitn_word_override;

#include "determinism/physics/hit_native/access.h"
#include "determinism/physics/hit_native/identities.h"
#include "determinism/physics/hit_native/owner.h"
#include "determinism/physics/hit_native/cast.h"
#include "determinism/physics/hit_native/site.h"
#include "determinism/physics/hit_native/resolve.h"
#include "determinism/physics/hit_native/status.h"
