/* Virtual players, types part: X4's numbers and the classes, the region, neighbour, census and store records,
 * the factory's numbers and function type (included first; C neighbours and tests use them). */

#define VPL_UNIVERSE 0x3d198f8u
#define VPL_PLAYER_NONE 0x3d196d8u
#define VPL_GAME 0x3d196f0u /* 9fc550's argument: +0x208 = the Universe pointer */
#define VPL_CONTROLLER_RVA 0x9fc550u
#define VPL_CONTROLLER_VTABLE 0x2c39488u
#define VPL_INPUT 0x6cf1560u
#define VPL_MAPPING 0x63e0u /* InputMapping multimaps in the input object (d898c0) */
#define VPL_REENTRY 0x38f4db4u
#define VPL_SLOTS_MAX 8u
#define VPL_STORES (VPL_SLOTS_MAX + 1u) /* slot 0 unused */
#define VPL_IMAGE_SPAN 0x6fa9000u
enum {
    VPL_SIM = 1,
    VPL_DEVICE = 2,
    VPL_LOCAL = 3,
    VPL_OPTION = 4,
    VPL_SHARED = 5,
    VPL_CONFIG = 6,
    VPL_CLASSES = 7
};
enum {
    VPL_BASE_IMAGE = 0,
    VPL_BASE_PLAYER = 1
};
typedef struct {
    unsigned char base, cls;
    unsigned offset, size;
    const char *name;
    unsigned char pointer;
} vpl_region;
#define VPL_BLOCK_MAX 0x600u
#define VPL_REGION_COUNT ((size_t)35) /* the rows of vpl_regions (c_kept_tables.h checks it) */
#define VPL_GUARD_COUNT 7u
typedef struct {
    unsigned offset, size;
    const char *name;
} vpl_neighbour;
enum {
    VPL_H_UNKNOWN = 0,
    VPL_H_FLIGHT,
    VPL_H_PLAYER,
    VPL_H_WEAPON,
    VPL_H_HUD,
    VPL_H_WALK,
    VPL_H_CLIENT,
    VPL_H_UI,
    VPL_H_ADDON,
    VPL_H_KINDS
};
typedef void *(*vpl_controller_fn)(void *);
typedef struct {
    unsigned char *base; /* image (production) or a test region */
    vpl_controller_fn controller; /* 9fc550 */
} vpl_env;
#define VPL_CENSUS_LIST 48u
typedef struct {
    unsigned char kind, cls;
    unsigned short id;
    unsigned rva;
} vpl_census_entry;
typedef struct {
    unsigned char data[VPL_BLOCK_MAX];
    unsigned length;
    int valid;
} vpl_store;
#define VPS_STOP_REASON 160u
#define VPS_FACTORY 0x8e0250u /* U::ComponentFactory::Create */
#define VPS_PLAYER_VTABLE 0x2b329a8u /* U::Player, primary vtable */
#define VPS_PLAYER_CLASS 0x4c
#define VPS_EMPTY_STRING 0x31c0f60u /* the engine's empty std::string (size at +0x10) */
#define VPS_RENDER_FLAG 0x6cf1580u /* pointer; +8 written by 6fa8e0 */
#define VPS_CONTEXT_FLAG 0x38f0719u /* 730df0: context 0x46 requested */
#define VPS_SINGLETON 0x230u /* Universe player */
typedef void **(*vps_create_fn)(void *, void **, void *, void *, void *, void *, void *, void *, uint64_t,
                                void *, uint64_t, const void *, const void *, const void *, void *, uint64_t,
                                uint64_t);
#define VPS_GUARD_LIST 8u
