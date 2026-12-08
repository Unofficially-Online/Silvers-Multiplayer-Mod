/* Pilot aim, part: X4's vtable slots, functions, return sites and config fields; pins; the entries we take.
 * Mindless: every MindlessShootController's vtable (PFIRE_MINDLESS_VTABLE); U::Weapon: every gun's. */

/* ---- The aim: vtable slots and X4's functions ---- */

#define PAIM_VTABLE_SLOT 0xa8u /* slot 21: the aim */
#define PAIM_MINDLESS_AIM 0x7e72b0u
#define PAIM_MANUAL 0x7e8e60u /* PlayerShootController slot 15: X4's manual aim predicate */
#define PAIM_MANUAL_SLOT 0x78u /* slot 15: manual aim? */
#define PAIM_NOT_MANUAL 0xb38c0u /* Mindless: no */
#define PAIM_TARGET_SLOT 0x88u /* slot 17: the controller's target */
#define PAIM_NO_TARGET 0xa3a20u /* Mindless: none */
#define PAIM_TARGET_VIA 0x7e5740u /* slot 18 of every class: slot 17's answer */
#define PAIM_VIA_SLOT 0x90u /* slot 18 */
/* Weapon::Move after its slot 18 call at 8141ef: the target of the gimbal's turn */
#define PAIM_TURN_RETURN 0x8141f5u
/* slot 34: locked? (PlayerShootController 7e5c00: +0xb8; Mindless 0xb38c0: no) */
#define PAIM_LOCK_SLOT 0x110u
/* the aim assist option as 7e86fc reads it; 3: the value at PAIM_ASSIST_OTHER */
#define PAIM_ASSIST_MODE 0x2f4b9c4u
#define PAIM_ASSIST_OTHER 0x2f4b9c0u
/* squared distance: target, gun, 0, game time, 1 (Weapon::Move 813f5c), 2 (7e8ac0) */
#define PAIM_DISTANCE 0x3e1930u
#define PAIM_RANGE_SLOT 0x1ee8u /* the gun's range (its own vtable; Weapon::Move 8140c0) */
/* the config: *this +0x190 the factor on the range (8140cd), +0xc8, +0x294 */
#define PAIM_RANGE_SCALE 0x6cf1538u
/* PlayerShootController slot 21: the rules taken over here (pinned, never called) */
#define PAIM_PLAYER_AIM 0x7e8650u
/* (target, gun): the target's aim point nearest the gun or its centre, target frame */
#define PAIM_AIM_POINT 0x520fc0u
#define PAIM_CLASS_OF 0x7ad890u /* a macro's class 0x4d data: +0x318 the aim assist flag (7e8738) */
#define PAIM_MACRO_OF 0x59e100u /* a macro's class 0x24 data: +0x760 its aim targets (7e8a75) */
#define PAIM_ASSIST_STATE 0xb02450u /* GetAimAssistState: slot 34's one caller through a gun (the HUD icon) */
#define PAIM_CLASS_FLAG 0x318u
#define PAIM_AIM_TARGETS 0x760u
#define PAIM_LARGE_SLOT 0x1bf0u /* the target's vtable: the kind the minimum distance applies to (7e8a62) */
#define PAIM_CONE 0xc8u /* config: the cone's cosine */
#define PAIM_MIN_DISTANCE 0x294u /* config: the lock's minimum distance */
#define PAIM_EPSILON 1e-27f /* 7e8953: added to each squared length before the root */
#define PAIM_LOCK_FRESH 2u /* slot 34: locked at this tick or the one before */

/* ---- The dots and X4's player lead (dots.h) ---- */

/* slot 16: a player's controller? (PlayerShootController 9c980 yes, Mindless b38c0 no) */
#define PAIM_PLAYER_SLOT 0x80u
#define PAIM_YES 0x9c980u
/* slot 11: the barrel ray's distance (Player 7e5be0: +0xa8; Mindless 1538d0: 1) */
#define PAIM_REACH_SLOT 0x58u
/* slot 13: the target's distance (Player 7e5bf0: +0xac; Mindless 1538d0: 1) */
#define PAIM_TARGET_DISTANCE_SLOT 0x68u
#define PAIM_ONE 0x1538d0u /* 1.0f */
#define PAIM_DOT_SLOT 0x2088u /* U::Weapon's vtable: draw this gun's aim dot? 81bb50 */
#define PAIM_DOT_ASKED 0x81bb50u
#define PAIM_DOT_ASK_RETURN 0x81bb6eu /* 81bb50 after its slot 16 call at 81bb68 */
#define PAIM_DOT_RENDER 0x81b92au /* Weapon vfunc 693 (81b900) after its 0x2088 call at 81b924 */
#define PAIM_DOT_RENDER2 0x81bae5u /* Weapon vfunc 695 (81b960) after its 0x2088 call at 81badf */
#define PAIM_DOT_TARGET_RETURN 0x81d786u /* 81d700 (the dot's place) after slot 13 at 81d783 */
#define PAIM_DOT_REACH_RETURN 0x81d796u /* ...after slot 11 at 81d793 */
/* 81bbc0 (the dot's draw) after slot 13 at 81bfc6: in or out of range */
#define PAIM_DOT_COLOUR_RETURN 0x81bfc9u
#define PAIM_HUD_LEAD_RETURN 0x815636u /* 815330 (the HUD's lead marker) after its slot 16 call at 815630 */
/* X4's +0xac without a target: the root of FLT_MAX (Weapon::Move 813eea, 81471f) */
#define PAIM_DOT_FAR 1.8446743e19f

/* ---- Pins ---- */

static const struct {
    unsigned rva, size;
    const char *sha;
} paim_pins_list[] = {
        {PAIM_MINDLESS_AIM, 429u, "7db8ca6a7f7bb3e70f130b12451f3e553fcb1c4e186010dab024c216c236aded"},
        {PAIM_MANUAL, 40u, "f98e25330df0d4fd58bc9216ee921abea58906f1d77f560b7231e580dadb7f2f"},
        {PAIM_NO_TARGET, 11u, "7e90c224728a8e94ca0a7381c44b1d32267555c755fab186741292f999f25446"},
        {PAIM_NOT_MANUAL, 3u, "01cb47d078b4841b8408ec4fe278efa83115c6f6e101972987507d2b2b57dcf0"},
        {PAIM_DISTANCE, 96u, "c7854f4aa35006c61ed129716bdf5f287636210944ee50aebd7e16d12e976e24"},
        {PAIM_TARGET_VIA, 27u, "3629c7bb772dbc62f9d54335b3cb235c05b4dab2b3810cac75ea24f905506cd2"},
        {PAIM_PLAYER_AIM, 1379u, "f20d8c3f389550961e8198ce56ee827dd4c612acdfd13ce6c5dbfd52f73893dd"},
        {PAIM_AIM_POINT, 283u, "9260b3cb196bc84cfebdeaca9ebc0ef64d2b8d5983edf242f79ad49f29112eab"},
        {PAIM_CLASS_OF, 193u, "d1d7f1a6fc755432e9c70f5f963cba12008a85fd9b25d3d5dbec9cb78f0ee958"},
        {PAIM_MACRO_OF, 193u, "f2793ef7f9216e6315138ed54b8105fef03181728f7b7155e858bfe428efd81a"},
        {PAIM_ASSIST_STATE, 312u, "b9b6e5d0b83f22e47814450466769ed2d7eaba07e7977aeeffff581df3e6d6d2"},
        {PAIM_DOT_ASKED, 108u,
         "82bf6a4b51b01ca86081f1d577f2f5e28b432434305316f6fe1229e7724def36"}, /* the dot's predicate */
        {0x81b900u, 95u,
         "e35d3b397b6731c7352123675cb5ec598f6487652ebf0556fbda446a5111c270"}, /* vfunc 693: asks and draws */
        {0x81b960u, 485u,
         "244fff2b1c13d38d51c4fdef0c27d60715790b8ef77d0f47f522846b5ae682ae"}, /* Weapon vfunc 695: the same */
        {0x81bbc0u, 1914u,
         "d3ee988baf59209d3316aa26fccb8463b6d0b6429c513ff76e8a76c5253d3606"}, /* the dot's draw */
        {0x81d700u, 439u,
         "32d5e4f1b786eb4921bec9b49a169739cee5c73b12e925bc01ecb4b851a00fd1"}, /* the dot's place */
        {0x815330u, 1232u,
         "0f96acd4c9e658a053f9ed1df35b93071bb994cfe481a3282beea6b81bb3e626"}, /* the HUD's lead marker */
        {0x7e7460u, 2088u,
         "8615260430dd2227b380a3a6d399ef414078f32332c81014dbff37f9fb624243"}}; /* X4's lead (a10: evasion) */

/* ---- The vtable entries we take ---- */

/* Each entry: the vtable, the slot, X4's function there, ours. All but the last are the Mindless vtable's;
 * the last is U::Weapon's. */
typedef unsigned char (*paim_manual_fn)(void *);
typedef void **(*paim_target_fn)(void *, void **, void *);
typedef float (*paim_float_fn)(void *);
static unsigned char paim_aim(void *, float *, float *, void *, void *, void *, float, float, unsigned char,
                              unsigned char, unsigned char, unsigned char, unsigned char);
static unsigned char paim_manual_get(void *controller);
static void **paim_target_get(void *controller, void **out, void *weapon);
static void **paim_via_get(void *controller, void **out, void *weapon);
static unsigned char paim_locked_get(void *controller);
static unsigned char paim_player_get(void *controller);
static float paim_reach_get(void *controller);
static float paim_target_distance_get(void *controller);
static unsigned char paim_dot_get(void *weapon);
static const struct {
    unsigned vtable, slot, target;
    void *ours;
    const char *why;
} paim_entries[] = {
        {PFIRE_MINDLESS_VTABLE, PAIM_MANUAL_SLOT, PAIM_NOT_MANUAL, (void *)paim_manual_get, "vtable_manual"},
        {PFIRE_MINDLESS_VTABLE, PAIM_TARGET_SLOT, PAIM_NO_TARGET, (void *)paim_target_get, "vtable_target"},
        {PFIRE_MINDLESS_VTABLE, PAIM_VTABLE_SLOT, PAIM_MINDLESS_AIM, (void *)paim_aim, "vtable_aim"},
        {PFIRE_MINDLESS_VTABLE, PAIM_VIA_SLOT, PAIM_TARGET_VIA, (void *)paim_via_get, "vtable_via"},
        {PFIRE_MINDLESS_VTABLE, PAIM_LOCK_SLOT, PAIM_NOT_MANUAL, (void *)paim_locked_get, "vtable_lock"},
        {PFIRE_MINDLESS_VTABLE, PAIM_PLAYER_SLOT, PAIM_NOT_MANUAL, (void *)paim_player_get, "vtable_player"},
        {PFIRE_MINDLESS_VTABLE, PAIM_REACH_SLOT, PAIM_ONE, (void *)paim_reach_get, "vtable_reach"},
        {PFIRE_MINDLESS_VTABLE, PAIM_TARGET_DISTANCE_SLOT, PAIM_ONE, (void *)paim_target_distance_get,
         "vtable_distance"},
        {PFIRE_WEAPON_VTABLE, PAIM_DOT_SLOT, PAIM_DOT_ASKED, (void *)paim_dot_get, "vtable_dot"}};
#define PAIM_ENTRIES (sizeof(paim_entries) / sizeof(*paim_entries))

/* X4's functions the range gate, the cone and the lock ask. */
typedef float (*paim_distance_fn)(void *, void *, void *, double, int);
typedef float (*paim_range_fn)(void *, unsigned);
typedef struct {
    const float *(*point)(void *, void *); /* 520fc0(target, gun) */
    unsigned char *(*class_of)(void *); /* 7ad890(macro) */
    unsigned char *(*macro_of)(void *); /* 59e100(macro) */
    paim_distance_fn distance; /* 3e1930 */
} paim_fns;
typedef unsigned char (*paim_large_fn)(void *);
