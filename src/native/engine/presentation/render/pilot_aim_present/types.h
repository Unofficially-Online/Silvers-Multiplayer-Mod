/* Pilot aim present, part: X4's code and fields it uses, the solve's constants, the pins and the records
 * (the gun table, the sample, the last frame). Included first by the umbrella. */

/* U::IKValue, at +0x678 of each 0x680-byte joint (its vbtable 0x2c450c0, +4: 0x678) */
#define PAIMP_VALUE_VTABLE 0x2c450d0u
#define PAIMP_VALUE_SLOT 0x28u /* its value: the thunk e83818 -> 474600, the joint's +0x08 */
#define PAIMP_VALUE_THUNK 0xe83818u
#define PAIMP_VALUE_AT 0x678u
#define PAIMP_VBT_OFFSET 0x2c450c4u /* the vbtable's offset of the IKValue */
/* (gun, out): the muzzle frame in the gun's frame (81d700's: the dot along its z row) */
#define PAIMP_MUZZLE 0x81cb80u
/* (gun, out, target, space): X4's lead of the gun on the target (the HUD's marker) */
#define PAIMP_LEAD 0x815330u
#define PAIMP_DOT_CALL 0x81bc2eu /* 81bbc0 (the dot's draw): its call of ... */
/* (gun, out point, space): the dot's place (pinned by players/input/pilot_aim.h) */
#define PAIMP_DOT_PLACE 0x81d700u
#define PAIMP_DOT_STUB 0x8e0u /* on the slots' near page */
/* U::Component::GetTransformRelativeTo (pinned by determinism/navigation/gate_sweep.h) */
#define PAIMP_GTR 0x3db8a0u
#define PAIMP_STATE_RETURN 0xb02558u /* GetAimAssistState after its slot 34 call at 0xb02552 */
#define PAIMP_DEF 0x58u /* the component's definition (e20370: [owner]+0x58) */
#define PAIMP_CHAINS 0x1c8u /* ... its chains: a vector of {begin, end, cap} of joint definitions */
#define PAIMP_DOFS 0x150u /* a joint definition's DOF vector: 12-byte entries {type 1..6, min, max} */
#define PAIMP_NO_CHAINS 0x394d340u /* e20370's empty defaults */
#define PAIMP_NO_DOFS 0x394d2c8u
#define PAIMP_JOINTS 4u
#define PAIMP_SAMPLE_AGE 2u /* ticks: an older sample is not shown */
#define PAIMP_ITERATIONS 6u
#define PAIMP_STEP 1e-3f /* rad: the Jacobian's difference */
#define PAIMP_DAMPING 1e-6f
#define PAIMP_CONVERGED 1e-4f /* rad: the barrel's angle off the aim, when not clamped */
static const struct {
    unsigned rva, size;
    const char *sha;
} paimp_pins_list[] = {
        {PAIMP_VALUE_THUNK, 19u, "4e175422d7c691534881fd802fcde97119283ed28b358e8bf262a074eb2bfff7"},
        {0x474600u, 6u,
         "aa402fd3d245c68d45de2119127b5f5df6575b7b25673c2d2e9bb18009abc60a"}, /* the value: movss xmm0,[rcx-0x18]; ret */
        {0xe20370u, 488u,
         "e145daf89feee6d906f69c7a06ae6009ce603f855651d04e319f0fba29e7302e"}, /* a bone's transform from its joints */
        {0xe22b70u, 1364u,
         "cc2d26f173592d0f711af3ee816481a61a01b3123c2035866cc8686c6e5a3812"}, /* a bone's frame */
        {0x81c960u, 541u,
         "ccbc84dfc72cf3becc51931243418e6822e749bb84eb505fe14872a567e10e1f"}, /* U::Weapon's frame slot 0x1ec8 */
        {PAIMP_MUZZLE, 294u, "28f69f6182127e4d0183f20c1d8020dd8cb82d09e3aa7e039719a5da527826a3"}};
typedef struct {
    unsigned char *at;
    float value, sim, lo, hi;
    int type;
} paimp_joint;
typedef struct {
    unsigned char *gun;
    unsigned count;
    int shown, locked;
    paimp_joint j[PAIMP_JOINTS];
} paimp_gun;
typedef struct {
    float *(*muzzle)(void *, float *); /* 81cb80 */
    float *(*lead)(void *, float *, void *, void *); /* 815330 */
    void (*place)(void *, float *, void *); /* 81d700 */
    void (*gtr)(void *, float *, double, void *, unsigned char); /* 3db8a0 */
} paimp_fns;
typedef float (*paimp_value_fn)(void *);
/* X4's ray through the cursor is this long. */
#define PAIMP_RAY 100000.0f
typedef struct {
    uint64_t tick;
    float point[3], now[3], ray[3];
    unsigned char steer;
    int valid, ray_ok;
} paimp_sample_record;
typedef struct {
    uint64_t tick;
    unsigned count;
    int locked;
    float shown[PAIMP_JOINTS], sim[PAIMP_JOINTS];
} paimp_last_record;
