/* MD presentation: what a mission's cue shows runs on its owner's client only.
 * MD runs on every client, so a cue one player owns showed its hints, menus, tint, fades and music to
 * every player. On the other clients the stock action is skipped; it changes no simulation state.
 * Also here: MD's player.isinfullscreenmenu answers false everywhere, so no script waits on one PC's menu.
 * Turn on: native_gate_missions_per_player, native_gate_help_per_player (both on); menu state: always.
 * Limits: spoken lines and the target monitor's picture run everywhere (speech_local.h, md_media.h).
 * History: docs/native/history/md_presentation.md */

/* How it works.
 * The 13 actions below are Scripts::*Action objects; MD's interpreter calls their vtable slot 3.
 * Each slot points at a wrapper. In an MD frame of a cue that slot k owns (mpp_show_slot), a client whose
 * own slot is not k skips the action; everywhere else X4's own function runs.
 * open_menu can cancel a running conversation, which is simulation state: that cancel is decided alike on
 * every client. The menu state is one call site that answers "no full-screen menu" while a session runs. */

/* Entry points (the Lua surface is presentation/ui/menus/lua/md_presentation_lua.h; the probe, frame thread).
 *   mdp_arm()                        gate.md_presentation(1): with missions per player, before the first tick
 *   mdp_help(on)                     gate.md_presentation_help(on): right after the arm
 *   mdp_wrap_0..12(node, exec, frame)  called by X4: slot 3 of the 13 actions, in MD frames
 *   mdp_status(out, capacity)        gate.md_presentation_status(): the OWNER_PRESENTATION row
 *   mdp_restore()                    core/gate.c, at the stop
 *   mdm_arm()                        gate.md_menu_state(1): every session, after the gate's start
 *   mdm_status(out, capacity)        gate.md_menu_state_status(): the MD_MENU_STATE_ARMED row
 *   mdm_restore()                    core/gate.c, at the stop */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_missions_per_player  default on: the probe arms the owner rule with it
 *   native_gate_help_per_player      default on; needs missions per player: the help of a frame nobody owns
 * The menu state has no switch: it is armed in every session.
 * No stop reason: a part that cannot arm leaves X4's code as it is and says why in its row. */

/* ---- X4 code this module needs ---- */

typedef void (*mdp_fn)(void *, void *, void *);
#define MDP_ACTIONS 13u
#define MDP_SLOT 0x18u /* vtable slot 3: the action's execute */
static const struct {
    const char *name;
    uint32_t vtable, execute;
} mdp_actions[MDP_ACTIONS] = {{"show_help", 0x2c0f760u, 0xb7a1b0u},
                              {"show_help_multi", 0x2c0f6e8u, 0xb7b1e0u},
                              {"show_help_overlay", 0x2c0f710u, 0xb7bfb0u},
                              {"remove_help_overlay", 0x2c0f7d8u, 0xb7c290u},
                              {"remove_help", 0x2c0f7b0u, 0xb7dfe0u},
                              {"show_notification", 0x2c0e0c0u, 0xbb9ab0u},
                              {"open_menu", 0x2c0c550u, 0xbf4320u},
                              {"set_cockpit_tint", 0x2c0b5e0u, 0xc08b80u},
                              {"unlock_achievement", 0x2c0aaf8u, 0xc1e8d0u},
                              {"fade_screen", 0x2c0a458u, 0xc32f10u},
                              {"music", 0x2c0abe8u, 0xc1db30u},
                              {"play_sound", 0x2c0abc0u, 0xc1d8e0u},
                              {"set_ambient_sound_state", 0x2c0ac60u, 0xc1e530u}};
/* Rows of the table the rules below name. */
#define MDP_OPEN_MENU 6u
#define MDP_HELP_LAST 4u
/* The node type of the conversation's own menu. */
#define MDP_CONV_MENU 0x7f0u

/* ---- State ---- */

/* Arming, the stock functions we replaced, the rules' switches: the frame thread, at arming and the stop. */
static mdp_fn mdp_original[MDP_ACTIONS];
static int mdp_installed[MDP_ACTIONS], mdp_armed;
static const char *mdp_why = "-";
static int mdp_menu_on;
static int mdp_help_on;
/* Counters of the status row: the frame thread, interlocked. */
static volatile LONG64 mdp_runs, mdp_skips[MDP_ACTIONS];
static volatile LONG64 mdp_menu_kept, mdp_menu_cancelled;
static volatile LONG64 mdp_help_held;
/* The menu state's arming: the frame thread, at arming and the stop. */
static int mdm_armed;
static const char *mdm_why = "-";

/* ---- Owner rule ---- */

static unsigned mpp_show_slot(void); /* players/missions/mission_owners.h */
/* This call is inside an MD frame of a cue another player owns. */
static int mdp_foreign(void) {
    if (!mdp_armed || !stats.active || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    const unsigned k = mpp_show_slot();
    return k && k != stats.slot;
}
/* Whose client shows the help of a frame nobody owns: the slot whose call scope is open, else slot 1. */
static unsigned mdp_help_owner(void) {
    const unsigned s = pstk_scope_slot;
    return s >= 1 && s <= PILOT_SLOTS ? s : 1u;
}

/* ---- open_menu and a running conversation ---- */

/* The conversation manager that open_menu would cancel for this node, or NULL.
 * The same branch as the menu by name in players/slots/pilot_death.h. */
static unsigned char *mdp_menu_cancels(const void *node) {
    uint32_t type = 0;
    if (!read_local((const unsigned char *)node + 8, &type, 4) || type == MDP_CONV_MENU) {
        return NULL;
    }
    return conv_running(image);
}

/* ---- The wrapper ---- */

/* One action's call: the open_menu rule, the owner rule and the help rule, else X4's own function. */
static void mdp_run(unsigned i, void *node, void *exec, void *frame) {
    /* open_menu would cancel a running conversation: decided alike on every client. */
    if (i == MDP_OPEN_MENU && mdp_menu_on && mdp_armed && stats.active && GetCurrentThreadId() == ui_thread) {
        const unsigned k = mpp_show_slot();
        unsigned char *manager = k ? mdp_menu_cancels(node) : NULL;
        if (manager) {
            const unsigned owner = cvo_owner_now() ? cvo_owner_now() : 1u;
            /* Another slot's conversation: not cancelled, and X4 opens no menu then. */
            if (owner != k) {
                InterlockedIncrement64(&mdp_menu_kept);
                InterlockedIncrement64(&mdp_skips[i]);
                return;
            }
            /* Slot k's own conversation: cancelled everywhere, the menu shown on client k only. */
            if (k != stats.slot) {
                conv_cancel(image, manager);
                InterlockedIncrement64(&mdp_menu_cancelled);
                InterlockedIncrement64(&mdp_skips[i]);
                return;
            }
        }
    }
    if (mdp_foreign()) {
        InterlockedIncrement64(&mdp_skips[i]);
        return;
    }
    /* The help of a frame nobody owns: on one client only. */
    if (i <= MDP_HELP_LAST && mdp_help_on && mdp_armed && stats.active && GetCurrentThreadId() == ui_thread &&
        !mpp_show_slot() && mdp_help_owner() != stats.slot) {
        InterlockedIncrement64(&mdp_help_held);
        InterlockedIncrement64(&mdp_skips[i]);
        return;
    }
    InterlockedIncrement64(&mdp_runs);
    mdp_original[i](node, exec, frame);
}
/* One wrapper per action: the vtable slot holds no index, the wrapper brings it. */
#define MDP_WRAP(i)                                                 \
    static void mdp_wrap_##i(void *node, void *exec, void *frame) { \
        mdp_run(i, node, exec, frame);                              \
    }
MDP_WRAP(0)
MDP_WRAP(1)
MDP_WRAP(2)
MDP_WRAP(3)
MDP_WRAP(4)
MDP_WRAP(5)
MDP_WRAP(6)
MDP_WRAP(7)
MDP_WRAP(8)
MDP_WRAP(9)
MDP_WRAP(10)
MDP_WRAP(11)
MDP_WRAP(12)
static const mdp_fn mdp_wrappers[MDP_ACTIONS] = {mdp_wrap_0,  mdp_wrap_1,  mdp_wrap_2, mdp_wrap_3, mdp_wrap_4,
                                                 mdp_wrap_5,  mdp_wrap_6,  mdp_wrap_7, mdp_wrap_8, mdp_wrap_9,
                                                 mdp_wrap_10, mdp_wrap_11, mdp_wrap_12};

/* ---- Install, help switch, restore ---- */

/* One vtable slot from expected to value by compare-and-swap; 1 when it held expected. */
static int mdp_slot_swap(unsigned i, void *expected, void *value) {
    void **slot = (void **)(X4P(mdp_actions[i].vtable) + MDP_SLOT);
    DWORD old, ignored;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((PVOID volatile *)slot, value, expected);
    VirtualProtect(slot, 8, old, &ignored);
    return actual == expected;
}
/* Every slot back that still holds our wrapper; 1 when none of ours is left. */
static int mdp_uninstall(void) {
    int clean = 1;
    for (unsigned i = 0; i < MDP_ACTIONS; i++) {
        if (mdp_installed[i]) {
            if (mdp_slot_swap(i, (void *)mdp_wrappers[i], (void *)mdp_original[i])) {
                mdp_installed[i] = 0;
            } else {
                clean = 0;
            }
        }
    }
    return clean;
}
/* gate.md_presentation(1): before the first tick, on the frame thread, so no action is inside a slot now.
 * Every vtable must hold the stock execute of build 9.00; one that does not refuses the whole module. */
static int mdp_arm(void) {
    if (mdp_armed) {
        return 1;
    }
    if (!image || !stats.active) {
        mdp_why = "not_started";
        return 0;
    } /* the gate's start finds the image */
    if (stats.issued || GetCurrentThreadId() != ui_thread) {
        mdp_why = "late_or_thread";
        return 0;
    }
    for (unsigned i = 0; i < MDP_ACTIONS; i++) {
        void *now = NULL;
        if (!read_local(X4P(mdp_actions[i].vtable) + MDP_SLOT, &now, 8) ||
            now != (void *)(X4P(mdp_actions[i].execute))) {
            mdp_why = mdp_actions[i].name;
            return 0;
        }
    }
    for (unsigned i = 0; i < MDP_ACTIONS; i++) {
        mdp_original[i] = (mdp_fn)(X4P(mdp_actions[i].execute));
        if (!mdp_slot_swap(i, (void *)mdp_original[i], (void *)mdp_wrappers[i])) {
            mdp_uninstall();
            mdp_why = "swap";
            return 0;
        }
        mdp_installed[i] = 1;
    }
    mdp_runs = 0;
    memset((void *)mdp_skips, 0, sizeof(mdp_skips));
    mdp_armed = 1;
    mdp_why = "-";
    mdp_menu_kept = mdp_menu_cancelled = 0;
    mdp_help_held = 0;
    mdp_menu_on = hash_ok(X4P(0xbf4500u), 0xa5u,
                          "50719254f93854ed58cc683d48d1b6d107daaec95d89d8c4cd797cf6434c5184") &&
                  hash_ok(X4P(CONV_CANCEL), CONV_CANCEL_SIZE, CONV_CANCEL_SHA);
    return 1;
}
/* gate.md_presentation_help(1|0): the help rule on or off, after the arm. */
static int mdp_help(int on) {
    if (!mdp_armed) {
        return 0;
    }
    mdp_help_on = on ? 1 : 0;
    return 1;
}
/* The session's end: the stock functions back in their slots. */
static void mdp_restore(void) {
    mdp_help_on = 0;
    if (!mdp_armed) {
        return;
    }
    if (!mdp_uninstall()) {
        mdp_why = "restore";
    }
    mdp_armed = 0;
}

/* ---- Status ---- */

/* The OWNER_PRESENTATION row; by= lists the skips of each action in the table's order. */
static int mdp_status(char *out, size_t capacity) {
    unsigned installed = 0;
    long long skipped = 0;
    for (unsigned i = 0; i < MDP_ACTIONS; i++) {
        installed += mdp_installed[i] != 0;
        skipped += (long long)mdp_skips[i];
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", mdp_armed);
    status_key(&row, "installed");
    status_append_uint(&row, installed);
    status_append_text(&row, "/");
    status_append_uint(&row, MDP_ACTIONS);
    status_i64(&row, "ran", mdp_runs);
    status_i64(&row, "skipped", skipped);
    status_key(&row, "menu");
    status_append_int(&row, mdp_menu_on);
    status_append_text(&row, ":");
    status_append_i64(&row, mdp_menu_kept);
    status_append_text(&row, ":");
    status_append_i64(&row, mdp_menu_cancelled);
    status_key(&row, "help");
    status_append_int(&row, mdp_help_on);
    status_append_text(&row, ":");
    status_append_i64(&row, mdp_help_held);
    status_text(&row, "why", mdp_why);
    status_key(&row, "by");
    for (unsigned i = 0; status_fits(&row) && i < MDP_ACTIONS; i++) {
        status_append_text(&row, i ? "/" : "");
        status_append_i64(&row, mdp_skips[i]);
    }
    return status_end(&row);
}

/* ---- MD's menu state ---- */

/* The property evaluator's call of "is a full-screen menu displayed" for player.isinfullscreenmenu. */
#define MDM_SITE 0xcdaa75u
#define MDM_PIN 0xcdaa55u /* 64 bytes around the site: this property's and its neighbours' evaluation */
#define MDM_PIN_SHA "6bff3d2b92c3f1b4ee546d2eae00c355e212004eb0a5f0196d4b9e2e749c5215"
static const unsigned char mdm_stock[5] = {0xe8, 0x96, 0x2c, 0xbf, 0xff}; /* call 0x8cd710 */
static const unsigned char mdm_patched[5] = {0x31, 0xc0, 0x90, 0x90, 0x90}; /* xor eax,eax; nop x3 */
static int mdm_pin_image(void) {
    return hash_ok(X4P(MDM_PIN), 64, MDM_PIN_SHA);
}
static int (*mdm_pin)(void) = mdm_pin_image; /* tests replace it */
/* Five bytes of the site from expected to value; 0 when the site holds something else. */
static int mdm_write(const unsigned char *expected, const unsigned char *value) {
    unsigned char *at = X4P(MDM_SITE);
    DWORD old, ignored;
    if (memcmp(at, expected, 5) || !VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    memcpy(at, value, 5);
    VirtualProtect(at, 5, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), at, 5);
    return 1;
}
/* gate.md_menu_state(1): after the gate's start, before the first tick, on the frame thread. */
static int mdm_arm(void) {
    if (mdm_armed) {
        return 1;
    }
    if (!image || !stats.active) {
        mdm_why = "not_started";
        return 0;
    } /* the gate's start finds the image */
    if (stats.issued || GetCurrentThreadId() != ui_thread) {
        mdm_why = "late_or_thread";
        return 0;
    }
    if (!mdm_pin()) {
        mdm_why = "pin";
        return 0;
    }
    if (!mdm_write(mdm_stock, mdm_patched)) {
        mdm_why = "site";
        return 0;
    }
    mdm_armed = 1;
    mdm_why = "-";
    return 1;
}
static void mdm_restore(void) {
    if (!mdm_armed) {
        return;
    }
    if (!mdm_write(mdm_patched, mdm_stock)) {
        mdm_why = "restore";
    }
    mdm_armed = 0;
}
/* The MD_MENU_STATE_ARMED row, with the two first bytes at the site. */
static int mdm_status(char *out, size_t capacity) {
    /* Before the gate's start there is no image to read the site from. */
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", mdm_armed);
    status_key(&row, "site");
    status_append_hex_digits(&row, image ? X4P(MDM_SITE)[0] : 0u, 2);
    status_append_hex_digits(&row, image ? X4P(MDM_SITE + 1)[0] : 0u, 2);
    status_text(&row, "why", mdm_why);
    return status_end(&row);
}
