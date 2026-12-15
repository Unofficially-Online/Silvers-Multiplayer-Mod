/* The original calls and surrounding instructions are pinned on every supported image.
 * The same input target feeds both the observer and the replacement. */
#define TLOOK_SITE 0xd7ec31u
#define TLOOK_BACK 0xd7ec4cu
#define TLOOK_PIN 0xd7ec1cu
#define TLOOK_PIN_SIZE 0x37u
#define TLOOK_PIN_SHA "f83d5222e3c1abee5af50e71eb3e5a2be7715cd43af129d6f601b38efbc14435"
#define TLOOK_PLACE_LEA 0xd7ec10u

#define TLOOK_USE 0xd7ec67u
#define TLOOK_EMPTY 0x6b66000u
#define TLOOK_SLOT 0x14c0u
static const unsigned char tlook_original[5] = {0x48, 0x8b, 0x03, 0x48, 0x8b};
static const unsigned char tlook_lea[4] = {0x48, 0x8d, 0x55, 0x90};
static const unsigned char tlook_use[16] = {0x0f, 0x58, 0x57, 0x10, 0x0f, 0x28, 0x75, 0x90,
                                            0x0f, 0x58, 0xf2, 0x0f, 0x29, 0x75, 0x90, 0xeb};
