/* Ship bodies, part: the numbers, the original bytes and the types tests and neighbours use (outside the Rust
 * switch). */

/* ---- X4's code and data (9.00 addresses; the build table maps later builds) ---- */

#define SBODY_STOP_REASON 228u
#define SBODY_FN 0x7d7f60u /* U::Ship::vfunc876: does the ship want its physics bodies at this level */
#define SBODY_FN_SIZE 0x3a8u
#define SBODY_FN_SHA "0333dd237e07837ec2ebd16964e19ef92909f28c3928c1479e94670b36052f02"
/* U::Component::GetTransformRelativeTo(component, inout PosRot, time, space, 0) */
#define SBODY_GTR 0x3db8a0u
/* its first 0x40 bytes */
#define SBODY_GTR_SHA "bb8585368571f53e76ee392e85d1477845539c1e2db1ad1abf3a37c8c4dec521"
#define SBODY_RANGE X4_RVA_SHIP_PHYSICS_BODY_RANGE_SQUARED /* 6.25e10f: (250 km) squared */
#define SBODY_RANGE_SHA "a5a31df40962a98e411a9e40c3bd57c5c02621a5e9c54ecfa0ee2c431ef58986"
/* the three rotation rows slot 876 starts its PosRots from */
#define SBODY_TEMPLATE X4_RVA_RDATA_FLOAT_IDENTITY_4X4
#define SBODY_TEMPLATE_SHA "31cfe40cbf2cff090f2776a574a157ff4dc1119954f6be87cf98c285b067ee98"
/* cmp rbx, rdi; je 0x7d8081: X4's player in the anchor zone, too far: no body */
#define SBODY_ZONE_SITE 0x7d81c0u
#define SBODY_FAR_SITE 0x7d82fbu /* ja 0x7d8081: X4's player more than 250 km from the ship: no body */
#define SBODY_FALSE 0x7d8081u /* xor al, al: the answer no */
#define SBODY_TRUE 0x7d8301u /* mov al, 1: the answer yes */
#define SBODY_ZONE_GOON 0x7d81c9u /* X4's player elsewhere: X4's second test */
#define SBODY_PAGE 0x1000u
#define SBODY_STUB_FAR 0x80u /* the second stub's offset on the page */
static const unsigned char sbody_zone_original[9] = {0x48, 0x3b, 0xdf, 0x0f, 0x84, 0xb8, 0xfe, 0xff, 0xff};
static const unsigned char sbody_far_original[6] = {0x0f, 0x87, 0x80, 0xfd, 0xff, 0xff};

/* GetTransformRelativeTo's prototype, and X4's functions and data the rule uses (sbody_pins fills
 * them from the image; tests fill their own). */
typedef void (*sbody_gtr_fn)(void *component, float *inout, double time, void *space, unsigned char flag);
typedef struct {
    sbody_gtr_fn gtr;
    const float *range, *rows;
    double *(*now)(void);
} sbody_fns;
