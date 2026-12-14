/* Escort present, types: X4's code the module changes and pins, the near page's layout and the hook type,
 * shared by the C module and its Rust shell (presentation/render/escort_present.h) and by the tests.
 * History: docs/native/history/escort_present.md */

#ifndef LOCKSTEP_ESCORT_PRESENT_TYPES_H
#define LOCKSTEP_ESCORT_PRESENT_TYPES_H

/* ---- X4 code it changes ---- */

#define ESC_REL 0x8c71e0u /* the UI's "own property" test of a component */
#define ESC_REL_SIZE 0x100u
#define ESC_REL_SHA "66467379c0487224c5fe4a1973e1478d83ced9741010cc13b5e71e243fecfed6"
static const unsigned char esc_rel_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x20}; /* mov [rsp+0x20],rbx */
static const uint32_t esc_rel_callers[3] = {0xafe421u, 0xb06517u, 0xb068ceu}; /* GetRelationStatus, 3, 4 */
#define ESC_MAP 0xdb6770u /* UniverseMapBehavior: an object's icon colour (the map, the HUD radar) */
#define ESC_MAP_SIZE 0x140u
#define ESC_MAP_SHA "406a035b7327c53516608ea71652af39a04acbaafb32260649c82372fc101150"
#define ESC_OWNED 0x3e88d0u /* the player faction owns it and it is not the player's own ship */
static const uint32_t esc_map_sites[2] = {0xdb6823u,
                                          0xdb6865u}; /* call 0x3e88d0, rcx = the object (mov rcx,rbx) */
#define ESC_SITES 2u
#define ESC_REL_STUB 0x00u /* on this module's own near page */
#define ESC_REL_TRAMPOLINE 0x20u /* mov [rsp+0x20],rbx; then on at +5 */
#define ESC_MAP_STUB 0x40u
#define ESC_MAX 16u
typedef unsigned char (*esc_fn)(unsigned char *component);

#endif
