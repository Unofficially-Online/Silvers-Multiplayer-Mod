/* Class and controller identifiers and bounds for the active motion bank. */
#define MDG_ZONE 0x2b66080u                /* U::Zone */
#define MDG_SECTOR 0x2b1ea48u              /* U::Sector */
#define MDG_CLUSTER 0x2aa2498u             /* U::Cluster */
#define MDG_HIGHWAY 0x2b091e0u             /* U::Highway */
#define MDG_NAV_VTABLE 0x2c51158u          /* U::NavigationController */
#define MDG_BANK_INDEX 0x38f4ee4u /* g_PathingStateBufferIndex: the pathing bank the step produced */
#define MDG_FIND 0xced70u /* the component lookup (map, runtime ID, 4) */
#define MDG_MAP 0x6cf1500u /* its map */
#define MDG_STATION 0x2b764d8u /* U::Station */
#define MDG_BAY 0x2ad9ca0u /* U::DockingBay (ANIMC_DOCK_VT) */
#define MDG_DOCK_CHILDREN 65536u /* children a near space's docked walk reads at most a step */
#define MDG_DOCK_DEPTH 4u /* station or L/XL ship -> holder (-> holder) -> bay -> ship */
#define MDG_PLATFORM 0x208u /* [bay+0x208]: its animations; +0x48 the IK system 0x544cc0 moves */
#define MDG_PLATFORM_IK 0x48u
#define MDG_PLATFORM_JOINT 0x680u
#define MDG_PLATFORM_MAX 8u /* chains, and joints a chain, read at most */
/* Classes whose children hold docking bays (the 9 Dec census: every bay's parent): U::DockArea,
 * U::BuildModule, U::BuildStorage and two station module classes (0x2b518c8, 0x2b57900). */
static const uint32_t mdg_bay_holders[5] = {0x2adbdc0u, 0x2aa89d8u, 0x2aaca18u, 0x2b518c8u, 0x2b57900u};
static const uint32_t mdg_ship_types[5] = {0x2b7d738u, 0x2b7feb8u, 0x2b82440u, 0x2b9bff8u,
                                           0x2b99a88u}; /* Ship XS, S, M, L, XL */
