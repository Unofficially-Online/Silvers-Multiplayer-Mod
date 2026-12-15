/* Counter range, sites and opcode checked by both native test builds. */
#define RSTATS_BLOCK 0x6adfc68u     /* first word read */
#define RSTATS_WORDS 75u            /* through the last counter known */
#define RSTATS_INIT 0xfa81e8u /* the block's zeroing at X4's start */
#define RSTATS_LOD_INC 0x74ffe9u /* a counter's increment in the LOD pick */
#define RSTATS_EFFECT_INC 0xd7241fu /* a counter's increment in EffectObject creation */
static const unsigned char rstats_inc_pin[2] = {0xff, 0x05};
