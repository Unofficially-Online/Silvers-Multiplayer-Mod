/* Faction present, part: the module's types and constants (no variable, no function). */

/* ---- The faction tree ---- */

/* X4's faction table, its tree nodes and the faction objects inside them. */
#define FPRES_TABLE 0x6cf15f8u
#define FPRES_ANCHOR 0x10u
#define FPRES_BEGIN 0x20u /* anchor: the leftmost node */
#define FPRES_N_PARENT 0x0u
#define FPRES_N_LEFT 0x8u
#define FPRES_N_RIGHT 0x10u
#define FPRES_N_KEY 0x20u
#define FPRES_N_FACTION 0x30u
#define FPRES_F_HASH 0x8u
#define FPRES_F_ID 0x10u
#define FPRES_F_ID_SIZE 0x20u
#define FPRES_DEPTH 64u
typedef struct {
    uint32_t rva;
    uint8_t size;
    uint8_t bytes[9];
} fpres_pin;

/* ---- X4's "known to" entry ---- */

#define FPRES_KNOWN 0x4b73b0u /* (the set of an object or a space, a faction): known to it */
#define FPRES_KNOWN_SIZE 0x64u
#define FPRES_KNOWN_SHA "3ccec8825ab4042f6a2fe0df55d796be29d56682ae50973987440a0cab16eb55"
#define FPRES_KNOWN_YES 0x4b7411u /* its "mov al,1; ret", where the first test jumps */
/* on the slots' near page: free between the animation listeners' (to 0x553) and 0x900 */
#define FPRES_KNOWN_STUB 0x580u
#define FPRES_KNOWN_TRAMPOLINE 0x5e0u /* its first two instructions, the short jump as a near one; then on */
typedef unsigned char (*fpres_known_fn)(void *set, void *faction);

/* ---- X4's "info unlocked" entry ---- */

#define FPRES_INFO 0x643ef0u /* (the info manager, the kind, a component): unlocked for the player */
#define FPRES_INFO_SIZE 0xb5u
#define FPRES_INFO_SHA "65f0973c25788c0a6e9bbfb629e2e6847128993e318597862b06666528b54844"
#define FPRES_INFO_STUB 0x5a0u /* on the slots' near page, after the "known to" stub */
#define FPRES_INFO_TRAMPOLINE 0x5c0u /* the function's first two instructions, then on at +6 */
typedef unsigned char (*fpres_info_fn)(void *manager, int kind, unsigned char *component);

/* ---- X4's character lookup entry ---- */

#define FPRES_CAST 0x98c5c0u /* the character definition for (tags, factions, ...) or NULL */
#define FPRES_CAST_SIZE 0x141u
#define FPRES_CAST_SHA "b54d1e77690836d58b93d9f3f3212037cee82180638521a981b855b3b8f2be2b"
#define FPRES_CAST_STUB 0x600u /* on the slots' near page, after the "known to" trampoline (to 0x5f8) */
#define FPRES_CAST_TRAMPOLINE 0x620u /* its first instruction, then on at +5 */
typedef void *(*fpres_cast_fn)(void *definitions, void *tags, void *a3, unsigned char *factions,
                               unsigned char flag, void *a6);

/* ---- Discoveries: X4's SetKnown and IsClass slots ---- */

#define FPRES_SET_KNOWN_SLOT 758u
#define FPRES_IS_CLASS_SLOT 573u
