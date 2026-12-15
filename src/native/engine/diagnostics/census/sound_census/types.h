/* Sound census inputs, pinned spans and the native comparison record. */
#define SCEN_MANAGER 0x6cf15b8u
#define SCEN_TREE 0x90u                 /* the voices by definition */
#define SCEN_COUNTS 0x138u              /* the playing 2D voices; +4 the 3D ones */
#define SCEN_VOICE_VTABLE 0x2caf988u    /* XSfx::SoundInstance */
#define SCEN_CLASS_A 0x2f4bbc8u         /* the class volumes (7 floats each) */
#define SCEN_CLASS_B 0x2f4bba8u
#define SCEN_CLASS_C 0x29dfe90u
#define SCEN_IAT_GETSOURCEF 0x1bc1790u  /* X4's imports of OpenAL32.dll */
#define SCEN_IAT_GETERROR 0x1bc17a0u
#define SCEN_AL_GAIN 0x100au
#define SCEN_AL_POSITION 0x1004u
#define SCEN_CURVE_MAX 8u    /* points of a distance curve read */
#define SCEN_MAX 64u         /* voices in one answer */
#define SCEN_WALK_MAX 4096u  /* tree nodes visited at most */
#define SCEN_NAME 40u        /* bytes of a definition's name */
static const struct {
    unsigned rva, size;
    const char *sha;
} scen_pins[] = {
        {0x14f1af0u, 902u,
         "ebb11cdc1d49e321f18f99c055a6c5e06c46095af069df1ce9f9312eb74ebad5"},   /* the gain's factors */
        {0x14f1740u, 793u,
         "6698aed37d34e78bed14987ee22b534e210a3509da4894349c5d3b1c9762809f"}, /* the distance attenuation */
        {0x14f1120u, 977u,
         "75faed7727102adae99fddbff055fa74cd86387549bcbde9db7072015dfdee4c"}, /* the placement and occlusion */
        {0x14f4730u, 210u,
         "1ed809811f1d83bae061638a28caaf442f25d5598bbfaa01fb9dba5c4344c25d"}, /* AL_GAIN set */
        {0x14f6700u, 703u,
         "fabbdee3f70f2fc975b9a1be68ace8237809e8bc7ed3bcba3b9d6135134cc125"}, /* the update's walk of the tree */
        {0x14f1500u, 568u,
         "80dba5135c4850c42fd6a757a1d1a99890fb4dbaa199bd48c27cc4368296da05"}}; /* the voice's update */
/* One voice as the answer shows it. */
typedef struct {
    uint64_t emitter; /* the emitter component's runtime ID, 0 none */
    float gain, att, vol, var, fade, pos, eff;
    uint32_t flags, state, mode;
    unsigned char dim, filter;
    char name[SCEN_NAME];
} scen_voice;

typedef void (*scen_get_f)(unsigned, unsigned, float *);
typedef unsigned (*scen_error_f)(void);
