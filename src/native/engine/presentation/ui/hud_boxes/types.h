/* HUD boxes, types: X4's numbers, the Lua constants and X4's function table's type, shared by the C module
 * and its Rust shell (presentation/ui/hud_boxes.h).
 * History: docs/native/history/hud_boxes.md */

#ifndef LOCKSTEP_HUD_BOXES_TYPES_H
#define LOCKSTEP_HUD_BOXES_TYPES_H

/* ---- Constants ---- */

#define HBOX_MARKER "X4LAN_HBOX"
#define HBOX_SENTINEL "X4LAN_HBOX_STATE"
#define HBOX_CHUNK_MAX 8192u
#define HBOX_REGISTRY (-10000) /* LUA_REGISTRYINDEX (Lua 5.1) */
#define HBOX_NOREF (-2)
#define HBOX_TFUNCTION 6
#define HBOX_RESULTS 12
#define HBOX_SCENE_UPDATE 0x13aa510u /* Anark::CScene slot 5 */
#define HBOX_SCENE_PIN 0x5du /* up to its first call by address: the same bytes in every build */
#define HBOX_SCENE_SHA "887a9bc2b25830e342b56fb29782b059fe31aed162655fb67aca492b76cc0222"
/* a camera's view matrices emptied (X4's pre-pass; presentation/render/render_midstep.h pins it too) */
#define HBOX_BLOCKS 0x97a160u
#define HBOX_BLOCKS_SHA "2c9ca21614cb973bf3dbf263aeda926d5709fb084e0acc29f0930a24715b56f6"
#define HBOX_UI_LOCK 0x70u /* CUIController+78, from slot 6's object at +8 */
#define HBOX_SCENES_MAX 256u
#define HBOX_NODE_XY 0x18u /* a scene node's position.x, position.y (element+8: its node) */
/* LuaJIT's lua_State up to its top (GC64: base +0x20, top +0x28): what gettop reads */
#define HBOX_STATE_HEAD 0x30u
/* the caller record's room the Rust passes to the Lua debug calls (player_colours' pcol_debug fits) */
#define HBOX_DEBUG_BYTES 320u
_Static_assert(sizeof(pcol_debug) <= HBOX_DEBUG_BYTES, "hud_boxes: pcol_debug larger than HBOX_DEBUG_BYTES");

/* The scene's update and the camera's pre-pass: X4's functions, resolved at the first frame; the tests put
 * their own in. */
typedef void (*hbox_obj_fn)(void *);
typedef struct {
    hbox_obj_fn update, blocks;
} hbox_functions;

#endif
