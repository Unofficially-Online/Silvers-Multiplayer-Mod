/* MD media, part: the UI's four entries as pinned, the render targets' names, the module's state, and
 * the picture table. */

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

/* ---- State ---- */

/* X4's functions and the image: set at arming on the frame thread; tests set their own. */
static mdv_fns mdv_fn; /* the image's; tests set their own */
static unsigned char *mdv_base; /* the image, or a test region */
/* The picture table, one entry per started notification: the frame thread only, in MD frames, the probe's
 * frame and the UI hooks. */
static mdv_t mdv[MDV_MAX];
static unsigned mdv_seq; /* started notifications, in the simulation's order: the same on every client */
static unsigned char *mdv_made; /* the notification the action that runs now has made */
/* Arming and what is installed: the frame thread, at arming, the first frame and the stop. */
static int mdv_armed, mdv_slot_installed, mdv_site_installed, mdv_install_tried, mdv_pins_checked;
static int mdv_ui_installed[MDV_UI];
static unsigned char mdv_ui_patched[MDV_UI][6];
static unsigned char mdv_site_patched[5], mdv_conv_patched[5];
static int mdv_conv_pinned, mdv_conv_installed;
static const char *mdv_why = "-";
/* Counters of the status row: interlocked. */
static volatile LONG64 mdv_actions, mdv_started, mdv_replaced, mdv_failed, mdv_interactive, mdv_full,
        mdv_timeouts, mdv_gone, mdv_ui_starts, mdv_ui_none, mdv_ui_stops, mdv_ui_releases, mdv_ui_hidden,
        mdv_ui_shown, mdv_hidden_starts, mdv_refills;
static volatile LONG64 mdv_answers, mdv_answers_gone;
static volatile LONG64 mdv_conv_adds;

/* ---- Functions of other modules, defined further down the unit ---- */

static int mdv_lua_priority(lua_State *L), mdv_lua_start(lua_State *L), mdv_lua_stop(lua_State *L),
        mdv_lua_release(lua_State *L); /* core/gate.c */
/* presentation/ui/replay/conversation_owner.h: the conversation's owner slot, 0 nobody. */
static unsigned cvo_owner_now(void);
static unsigned mpp_show_slot(void); /* players/missions/mission_owners.h */
/* presentation/ui/menus/md_fullscreen.h: its list before X4's action, then the owner of what it made. */
static int mfs_before(void);
static void mfs_after(int marked, unsigned owner);

/* ---- The picture table ---- */

/* This module acts now: armed, a session running, on the frame thread. */
static int mdv_live(void) {
    return mdv_armed && stats.active && GetCurrentThreadId() == ui_thread;
}
/* The manager's listed cutscene that is this one, or has this ID when cutscene is NULL; NULL: not listed. */
static unsigned char *mdv_find_listed(unsigned char *manager, const unsigned char *cutscene, int id) {
    unsigned char *sentinel = NULL, *node = NULL;
    if ((!cutscene && !id) || !read_local(manager + 0x30, &sentinel, 8) || !sentinel ||
        !read_local(sentinel, &node, 8)) {
        return NULL;
    }
    for (unsigned steps = 0; node && node != sentinel && steps < MDV_LIST_MAX; steps++) {
        unsigned char *at = NULL;
        int at_id = 0;
        if (!read_local(node + 0x10, &at, 8)) {
            return NULL;
        }
        if (at && (cutscene ? at == cutscene : read_local(at + 8, &at_id, 4) && at_id == id)) {
            return at;
        }
        if (!read_local(node, &node, 8)) {
            return NULL;
        }
    }
    return NULL;
}
/* 1 when the manager lists this cutscene. */
static int mdv_listed(unsigned char *manager, const unsigned char *cutscene) {
    return cutscene && mdv_find_listed(manager, cutscene, 0) != NULL;
}
/* Two pictures share a monitor when one of them is everybody's or both are one player's. */
static int mdv_shares(unsigned a, unsigned b) {
    return !a || !b || a == b;
}
/* This client's monitor shows a picture of this owner (0: everybody's). */
static int mdv_shown_here(unsigned owner) {
    return !owner || owner == stats.slot;
}
/* An entry whose notification is still the one it was made for; one that is gone leaves the table. */
static mdv_t *mdv_valid(mdv_t *e) {
    if (!e->used) {
        return NULL;
    }
    if (mdv_fn.find(e->id) == (void *)e->note) {
        return e;
    }
    InterlockedIncrement64(&mdv_gone);
    memset(e, 0, sizeof(*e));
    return NULL;
}
/* The cutscene an entry started, while it runs (in the manager's list); else 0. */
static int mdv_running(const mdv_t *e) {
    unsigned char *manager = NULL;
    if (!e->cutscene || !read_local(X4B(mdv_base, MDV_MANAGER), &manager, 8) || !manager) {
        return 0;
    }
    return mdv_find_listed(manager, NULL, e->cutscene) ? e->cutscene : 0;
}
