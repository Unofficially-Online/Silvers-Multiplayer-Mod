/* Ship sound RNG, part: X4's start, its slot, the seven ship classes, the modes and our seed domain the
 * module, its tests and pilot_present share. */

#define SS_TARGET 0x7c8bc0u
#define SS_BODY 0x98u
#define SS_BODY_SHA "2cba1e39c86ca249094efd80bbad0003454208e3f71ad9d95fbbe36061fd1ff3"
#define SS_SLOT 0x23b8u
#define SS_VTABLES 7u
#define SS_STOP_REASON 140u /* 132 is the weapon fire module's */
#define SS_DOMAIN 0x58344c5353444e44ULL /* "X4LSSDND" */
enum {
    SS_OFF,
    SS_SPLIT,
    SS_OBSERVE
};
static const unsigned ss_vtables[SS_VTABLES] = {0x2b84a98u, 0x2b7d738u, 0x2b7feb8u, 0x2b82440u,
                                                0x2b9bff8u, 0x2b99a88u, 0x2b789b0u};
typedef uintptr_t (*ss_fn)(void *, void *, void *, uintptr_t);
