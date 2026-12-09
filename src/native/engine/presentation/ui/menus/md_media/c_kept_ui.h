/* MD media, kept C part: the UI's four entries as pinned (x4_build_table reads them here), their trampolines
 * (tests set their own), the render targets' names, and the functions of other modules the kept parts call.
 * C in both builds until the core offers near-page code (RESHAPE CORE-REQUESTS.md, lane ui-b, md_media). */

/* ---- X4 code this module needs: the UI's four entries, the render targets ---- */

/* The UI's four Lua entries; each starts with whole instructions in its first six bytes. */
// clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
static const struct {const char *name;uint32_t rva,size;const char *sha;unsigned char head[6];unsigned stub,trampoline;} mdv_ui[MDV_UI]={
    {"GetNotificationPriority",0xb11310u,0x91u,"aa0874ec421914c5b88d7186c31bd5cf2aa18b210421d37c039abf6e6f833289",{0x40,0x53,0x48,0x83,0xec,0x20},0x320u,0x340u},
    {"StartCutscene",MDV_LUA_START,MDV_LUA_START_SIZE,MDV_LUA_START_SHA,{0x40,0x53,0x55,0x56,0x41,0x54},0x360u,0x380u},
    {"StopCutscene",0xb14820u,0x82u,"15cd82d00328924a3796bc11149ae8053cb99af560017ff88747092e7460f471",{0x40,0x53,0x48,0x83,0xec,0x20},0x3a0u,0x3c0u},
    {"ReleaseNotification",0xb113b0u,0x8bu,"7563e16871813571a1269769026de597f5fbf4c2e6d75f196406b23c766f6949",{0x40,0x53,0x48,0x83,0xec,0x20},0x3e0u,0x400u}};
static mdv_lua_fn mdv_ui_original[MDV_UI];   /* the trampolines; tests set their own */
// clang-format on
/* The monitor script's own render target (ui/core/lua/monitors.lua config.smallRenderTarget). */
static const char mdv_target_name[] =
        "ui\\core\\presentations\\monitors\\monitors_recovered\\targetmonitor2-rendertarget";
/* Where another player's picture goes on this client: a texture name of our own without the "-rendertarget"
 * suffix, which the GFX system never renders. */
static const char mdv_hidden_name[] = "x4lan\\md_media\\hidden-call";

/* ---- Functions of other modules, defined further down the unit ---- */

static int mdv_lua_priority(lua_State *L), mdv_lua_start(lua_State *L), mdv_lua_stop(lua_State *L),
        mdv_lua_release(lua_State *L); /* core/gate.c */
/* presentation/ui/replay/conversation_owner.h: the conversation's owner slot, 0 nobody. */
static unsigned cvo_owner_now(void);
static unsigned mpp_show_slot(void); /* players/missions/mission_owners.h */
/* presentation/ui/menus/md_fullscreen.h: its list before X4's action, then the owner of what it made. */
static int mfs_before(void);
static void mfs_after(int marked, unsigned owner);
