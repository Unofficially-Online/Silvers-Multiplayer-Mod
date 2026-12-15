/* First-person controller sites, pinned at arm. */
#define FPCS_FN 0xd7d2e0u
#define FPCS_FN_SIZE 0x84u
#define FPCS_FN_SHA "bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"
#define FPCS_SITE_UPDATE 0xd813afu
#define FPCS_SITE_START 0xd7ceb4u
#define FPCS_UNIVERSE_PLAYER 0x230u
#define FPCS_POSITION 0x6ab8u
#define FPCS_STUB 0x00u
#define FPCS_STOP_REASON 264u
enum {
    FPCS_OFF = 0,
    FPCS_ON = 1,
    FPCS_OBSERVE = 2
};
typedef unsigned char (*fpcs_fn)(void);
static const struct {
    unsigned site, pin, size;
    const char *sha;
} fpcs_sites[2] = {{FPCS_SITE_UPDATE, 0xd813a0u, 0x42u,
                    "4746d0f431fb443a26ca001fb6e5a4e581460bd7ead4a88132ca602c06a812b8"},
                   {FPCS_SITE_START, 0xd7cea1u, 0x28u,
                    "4218ba019ddb027a1dc36aff49c443c494e2b8d4c4ce0981bb22bd134ee74fa1"}};
#define FPCX_FN 0x9fc0e0u
#define FPCX_FN_SIZE 38u
#define FPCX_FN_SHA "ed70c0f5555909c41f494954270197fcbd76dd039eb11ccb77dab5e4ad317931"
#define FPCX_SITE_LOOK 0xd7fed8u
#define FPCX_SITE_WALK 0xd80325u
#define FPCX_RSI 0xd7f932u
#define FPCX_STUB 0x40u
#define FPCX_CUTSCENE 0x3d19900u
#define FPCX_CUT_CAMERA 0xb0u
/* Each call with the bytes around it (the same on 9.00 and the hotfix: no RIP-relative
 * operand inside). */
static const unsigned char fpcx_look_bytes[24] = {0x0f, 0x29, 0x4d, 0x30, 0xe8, 0x03, 0xc2, 0xc7,
                                                  0xff, 0x84, 0xc0, 0x0f, 0x85, 0x8a, 0x00, 0x00,
                                                  0x00, 0x38, 0x86, 0xe0, 0x02, 0x00, 0x00, 0x74};
static const unsigned char fpcx_walk_bytes[34] = {
        0x80, 0xbe, 0xe0, 0x02, 0x00, 0x00, 0x00, 0x0f, 0x85, 0xfa, 0x09, 0x00, 0x00, 0xe8, 0xb6, 0xbd, 0xc7,
        0xff, 0x84, 0xc0, 0x0f, 0x85, 0xed, 0x09, 0x00, 0x00, 0xf3, 0x0f, 0x10, 0x86, 0x90, 0x02, 0x00, 0x00};
static const unsigned char fpcx_rsi_bytes[3] = {0x48, 0x8b, 0xf1};
static const struct {
    unsigned site, pin, size;
    const unsigned char *bytes;
} fpcx_sites[2] = {{FPCX_SITE_LOOK, FPCX_SITE_LOOK - 4u, sizeof(fpcx_look_bytes), fpcx_look_bytes},
                   {FPCX_SITE_WALK, FPCX_SITE_WALK - 13u, sizeof(fpcx_walk_bytes), fpcx_walk_bytes}};

static int fpcs_position(unsigned char *universe, int *position) {
    unsigned char *player = NULL;
    return universe && read_local(universe + FPCS_UNIVERSE_PLAYER, &player, 8) && player &&
           read_local(player + FPCS_POSITION, position, 4);
}

static int fpcx_has_camera(unsigned char *manager) {
    unsigned char *camera = NULL;
    return manager && read_local(manager + FPCX_CUT_CAMERA, &camera, 8) && camera;
}
