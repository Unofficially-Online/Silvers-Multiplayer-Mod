/* Conversation owner: the world's one conversation belongs to the player who started it.
 * X4 has one conversation for everybody and its MD cues act on "the player"; players 2..N could not talk.
 * The replayed start takes it for its slot; only the owner answers; the four conversation events run in the
 * owner's scope; its dialog and menus show on the owner's screen only. One conversation at a time.
 * Turn on: native_gate_conversation_slots, native_gate_conversation_ends (on; ends off with Linux players).
 * Limits: a conversation MD starts by itself has no owner (player 1's, shown everywhere).
 * History: docs/native/history/conversation_owner.md */

/* Entry points (the Lua surface is presentation/ui/replay/lua/conversation_owner_lua.h).
 *   cvo_arm()                     gate.conversation_owner(1): before the first tick; arms the cancel too
 *   cvo_ends_arm()                gate.conversation_ends(1): after cvo_arm, before the first tick
 *   cvo_check(), cvo_frame(tick)  gate.conversation_owner_frame: once per tick in the probe's frame.
 *                                 A dispatch slot no longer ours stops the probe (cvo_why slot_changed).
 *   cvo_take_for(slot, tick, g)   gate.conversation_owner_take: the apply of a replayed start or answer
 *   cvo_may(slot)                 gate.conversation_owner_may at the apply; at the capture,
 *                                 players/missions/ui_missions.h and ui_missions/ui_missions_lua.h
 *   cvo_owner_now()               presentation/ui/menus/md_media.h and md_presentation.h,
 *                                 players/slots/pilot_death.h, presentation/ui/replay/conversation_cancel.h
 *   cvo_join_state(), _restore()  gate.conversation_owner_state, _restore: hot join
 *   cvo_status(out, cap)          gate.conversation_owner_status: the CONVERSATION_OWNER row (bots parse it)
 *   cvo_restore()                 presentation/ui/replay/ui_replay.h uirep_restore, at the stop
 *   called by X4, UI thread       cvo_dispatch_0..3 (event vtable slot 2), cvo_dialog_start (dialog listener
 *                                 slot 322), cvo_menu_open (UI object slot 59) */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_conversation_slots   default on; needs native_gate_missions_per_player and the
 *                                    conversation family
 *   native_gate_conversation_ends    default on; needs the one above. Off in play sessions with Linux players
 *                                    (tools/build_play_overlay.py): the Linux gate has no twin. */

/* ---- Constants and X4 code: the four conversation events ---- */

#define CVO_EVENTS 4u
#define CVO_DISPATCH_SLOT 2u
/* ticks a start holds the conversation while the manager stays idle */
#define CVO_GRACE 150u
/* ticks an answer holds the conversation while nothing starts (about a second) */
#define CVO_ANSWER_GRACE 30u
#define CVO_IDLE 1
#define CVO_FINISHED 3u /* cvo_events' finished event */
#define CVO_ENDED 2u /* ticks after the release in which a finished event is the ended owner's */
static const struct {
    unsigned vtable, type, dispatch;
    const char *name;
} cvo_events[CVO_EVENTS] = {{0x2ba7f30u, 0x7c7610u, 0x9c6df0u, "started"},
                            {0x2ba7e18u, 0x7c7ba0u, 0x9c7040u, "next_section"},
                            {0x2ba7e88u, 0x5be920u, 0x9c7410u, "returned"},
                            {0x2ba7e50u, 0x7c8470u, 0x9c7680u, "finished"}};
typedef uint64_t (*cvo_dispatch_fn)(void *, void *, void *, double); /* (event, listener, source, time) */

/* ---- X4 code: the dialog listener and the conversation menu's call site ---- */

#define CVO_DIALOG_VTABLE 0x2bd2cd0u
#define CVO_DIALOG_SLOT 322u
#define CVO_DIALOG_FN 0xaf5270u
#define CVO_MENU_HOLDER 0x38f52b0u
#define CVO_MENU_SLOT 59u
#define CVO_MENU_CALL 0xbf4569u
#define CVO_MENU_RET 0xbf456fu
#define CVO_IMAGE_SIZE 0x6fa9000u
typedef void (*cvo_dialog_fn)(void *, void *, double);
typedef uint64_t (*cvo_menu_fn)(void *, void *, void *, void *);

/* ---- State ---- */

/* The arming, and the owner of now with its tick and hold: UI thread, the apply and the probe's frame. */
static int cvo_armed, cvo_installed;
static unsigned cvo_owner;
static uint64_t cvo_owner_tick;
static unsigned cvo_owner_grace = CVO_GRACE; /* the owner's hold while the manager stays idle */
static volatile LONG64 cvo_again;
static int cvo_owner_left_idle;
/* The owner a release ended, whose finished event comes in the next pass of due events. */
static int cvo_ends_on; /* native_gate_conversation_ends */
static unsigned cvo_ended; /* the owner the last release ended, and that release's tick */
static uint64_t cvo_ended_tick;
static volatile LONG64 cvo_ended_dispatches;
static cvo_dispatch_fn cvo_original[CVO_EVENTS]; /* X4's four dispatch functions */
static int (*cvo_state)(
        int *, int *); /* the manager's state and whether it holds a conversation (tests replace it) */
/* Counters: interlocked. */
static volatile LONG64 cvo_taken, cvo_busy, cvo_released, cvo_expired, cvo_dispatches, cvo_scoped, cvo_inside,
        cvo_unscoped, cvo_leave_failed, cvo_refused;
static const char *cvo_why = "-"; /* why arming failed, or slot_changed */
/* The owner's screen: X4's dialog listener and menu entries, set at arming and the stop. */
static cvo_dialog_fn cvo_dialog_original;
static cvo_menu_fn cvo_menu_original;
static void **cvo_menu_slot_at;
static int cvo_dialog_installed, cvo_menu_installed;
static uintptr_t cvo_menu_vtable_rva;
static volatile LONG64 cvo_dialogs_shown, cvo_dialogs_hidden, cvo_menus_shown, cvo_menus_hidden;

/* ---- Ownership: take, may, release ---- */

/* The manager is idle and holds no conversation. */
static int cvo_idle(void) {
    int state = -1, current = 0;
    return cvo_state && cvo_state(&state, &current) && state == CVO_IDLE && !current;
}
/* Once per tick, the probe's frame: the owner of now (0 nobody). */
static unsigned cvo_frame(uint64_t tick) {
    if (!cvo_armed || !cvo_owner) {
        return 0;
    }
    if (!cvo_idle()) {
        cvo_owner_left_idle = 1;
        return cvo_owner;
    }
    if (cvo_owner_left_idle) {
        if (cvo_ends_on) {
            cvo_ended = cvo_owner;
            cvo_ended_tick = tick;
        } /* its finished event comes in the next pass */
        cvo_owner = 0;
        cvo_owner_left_idle = 0;
        InterlockedIncrement64(&cvo_released);
    } else if (tick > cvo_owner_tick + cvo_owner_grace) {
        cvo_owner = 0;
        InterlockedIncrement64(&cvo_expired);
    }
    return cvo_owner;
}
/* The apply of slot's replayed start (grace CVO_GRACE) or answer (CVO_ANSWER_GRACE).
 * 1 the conversation is slot's, 0 busy: the same on every client. */
static int cvo_take_for(unsigned slot, uint64_t tick, unsigned grace) {
    if (!cvo_armed || slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    if (cvo_owner == slot && !cvo_owner_left_idle && cvo_idle()) { /* its own again: nothing started yet */
        cvo_owner_tick = tick;
        cvo_owner_grace = grace;
        InterlockedIncrement64(&cvo_again);
        return 1;
    }
    if (cvo_owner || !cvo_idle()) {
        InterlockedIncrement64(&cvo_busy);
        return 0;
    }
    cvo_owner = slot;
    cvo_owner_tick = tick;
    cvo_owner_left_idle = 0;
    cvo_owner_grace = grace;
    InterlockedIncrement64(&cvo_taken);
    return 1;
}
/* A start's take: the tests' shorthand. */
static __attribute__((unused)) int cvo_take(unsigned slot, uint64_t tick) {
    return cvo_take_for(slot, tick, CVO_GRACE);
}
/* The conversation's owner slot, 0 nobody or not armed: whose client shows its picture (md_media.h talk). */
static unsigned cvo_owner_now(void) {
    return cvo_armed ? cvo_owner : 0;
}
/* May slot answer the conversation of now? Its owner may; slot 1 also when nobody owns it (MD started it). */
static int cvo_may(unsigned slot) {
    if (!cvo_armed) {
        return slot == 1;
    }
    if (cvo_owner ? cvo_owner == slot : slot == 1) {
        return 1;
    }
    InterlockedIncrement64(&cvo_refused);
    return 0;
}

/* ---- Event dispatch in the owner's scope ---- */

/* One conversation event to one listener, inside the owner's scope with the generation open.
 * MD's conversation cues then see that player, and the instances they make are that player's. */
static uint64_t cvo_dispatch(unsigned i, void *event, void *listener, void *source, double time) {
    unsigned k = cvo_armed ? cvo_owner : 0;
    int entered = 0, opened = 0;
    if (cvo_armed && cvo_ends_on && i == CVO_FINISHED && cvo_ended &&
        stats.issued <= cvo_ended_tick + CVO_ENDED) { /* the ended one: X4 delivers it a pass late */
        k = cvo_ended;
        InterlockedIncrement64(&cvo_ended_dispatches);
    }
    InterlockedIncrement64(&cvo_dispatches);
    if (k >= 2 && GetCurrentThreadId() == ui_thread) {
        if (pstk_scope_slot == k) {
            InterlockedIncrement64(&cvo_inside);
            if (!mpp_generating) {
                opened = mpp_generate(k);
            }
        } else if (!pstk_scope_slot && mpp_call_enter(k)) {
            entered = 1;
            InterlockedIncrement64(&cvo_scoped);
            mpp_generate(k);
        } else {
            InterlockedIncrement64(&cvo_unscoped);
        }
    }
    const uint64_t result = cvo_original[i](event, listener, source, time);
    if (entered) {
        if (!mpp_call_leave(k)) {
            InterlockedIncrement64(&cvo_leave_failed);
        }
    } else if (opened) {
        mpp_generate(0);
    }
    return result;
}
static uint64_t cvo_dispatch_0(void *e, void *l, void *s, double t) {
    return cvo_dispatch(0, e, l, s, t);
}
static uint64_t cvo_dispatch_1(void *e, void *l, void *s, double t) {
    return cvo_dispatch(1, e, l, s, t);
}
static uint64_t cvo_dispatch_2(void *e, void *l, void *s, double t) {
    return cvo_dispatch(2, e, l, s, t);
}
static uint64_t cvo_dispatch_3(void *e, void *l, void *s, double t) {
    return cvo_dispatch(3, e, l, s, t);
}
static const cvo_dispatch_fn cvo_wrappers[CVO_EVENTS] = {cvo_dispatch_0, cvo_dispatch_1, cvo_dispatch_2,
                                                         cvo_dispatch_3};

/* ---- The four dispatch slots: pins, install, check, restore ---- */

static void **cvo_slot(const unsigned char *at, unsigned i) {
    return (void **)(X4B(at, cvo_events[i].vtable) + 8u * CVO_DISPATCH_SLOT);
}
/* The four vtables as we believe them: type at slot 1, dispatch at slot 2.
 * base is where the image's pointers point: the image itself in the game. */
static int cvo_pins(const unsigned char *at, uintptr_t base) {
    for (unsigned i = 0; i < CVO_EVENTS; i++) {
        uintptr_t slots[3];
        memcpy(slots, X4B(at, cvo_events[i].vtable), sizeof(slots));
        if (slots[1] != X4B(base, cvo_events[i].type) || slots[2] != X4B(base, cvo_events[i].dispatch)) {
            return 0;
        }
    }
    return 1;
}
static int cvo_swap(unsigned char *at, unsigned i, void *expected, void *value) {
    void **p = cvo_slot(at, i);
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
static int cvo_intact_at(const unsigned char *at) {
    for (unsigned i = 0; i < CVO_EVENTS; i++) {
        if (*cvo_slot(at, i) != (void *)cvo_wrappers[i]) {
            return 0;
        }
    }
    return 1;
}
static void cvo_restore_at(unsigned char *at) {
    if (!cvo_installed) {
        return;
    }
    for (unsigned i = CVO_EVENTS; i-- > 0;) {
        cvo_swap(at, i, (void *)cvo_wrappers[i], (void *)cvo_original[i]);
    }
    cvo_installed = 0;
    cvo_owner = 0;
    cvo_ended = 0;
}
static int cvo_install_at(unsigned char *at) {
    for (unsigned i = 0; i < CVO_EVENTS; i++) {
        cvo_original[i] = (cvo_dispatch_fn)*cvo_slot(at, i);
        if (!cvo_swap(at, i, (void *)cvo_original[i], (void *)cvo_wrappers[i])) {
            while (i-- > 0) {
                cvo_swap(at, i, (void *)cvo_wrappers[i], (void *)cvo_original[i]);
            }
            return 0;
        }
    }
    cvo_installed = 1;
    return 1;
}

/* ---- The owner's screen only ---- */

/* A dialog and the menus a conversation opens are UI: shown on the owner's client only.
 * The conversation itself runs on every client. */

/* This client shows nothing of the conversation of now: it has an owner, and the owner is another slot. */
static int cvo_foreign(void) {
    return cvo_armed && cvo_owner && cvo_owner != stats.slot;
}
/* The menu slot's verdict for one call: 1 hold it back, a foreign conversation's call from its branch. */
static int cvo_menu_hide(uintptr_t return_address) {
    return return_address == (uintptr_t)X4P(CVO_MENU_RET) && cvo_foreign();
}
static void cvo_dialog_start(void *listener, void *source, double time) {
    if (cvo_foreign()) {
        InterlockedIncrement64(&cvo_dialogs_hidden);
        return;
    }
    InterlockedIncrement64(&cvo_dialogs_shown);
    cvo_dialog_original(listener, source, time);
}
static uint64_t cvo_menu_open(void *ui, void *name, void *c, void *d) {
    const uintptr_t from = (uintptr_t)__builtin_return_address(0);
    if (cvo_menu_hide(from)) {
        InterlockedIncrement64(&cvo_menus_hidden);
        return 0;
    }
    if (from == (uintptr_t)X4P(CVO_MENU_RET)) {
        InterlockedIncrement64(&cvo_menus_shown);
    }
    return cvo_menu_original(ui, name, c, d);
}

/* ---- The owner's screen: pins, install, check, restore ---- */

static int cvo_slot_swap(void **p, void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
/* The call site of the conversation branch as we believe it: mov rcx,[rip->0x38f52b0] at 0xbf454f and
 * call [rax+0x1d8] at 0xbf4569; the dialog listener's slot (base: where the image's pointers point). */
static int cvo_screen_pins(const unsigned char *at, uintptr_t base) {
    static const unsigned char call[6] = {0xff, 0x90, 0xd8, 0x01, 0x00, 0x00};
    int32_t rel;
    memcpy(&rel, X4B(at, 0xbf4552u), 4);
    uintptr_t slot;
    memcpy(&slot, X4B(at, CVO_DIALOG_VTABLE) + 8u * CVO_DIALOG_SLOT, 8);
    return !memcmp(X4B(at, CVO_MENU_CALL), call, 6) && X4B(at, 0xbf454fu)[0] == 0x48 &&
           X4B(at, 0xbf4550u)[0] == 0x8b && X4B(at, 0xbf4551u)[0] == 0x0d &&
           X4REL(0xbf4556u, rel) == CVO_MENU_HOLDER && slot == X4B(base, CVO_DIALOG_FN);
}
/* The menu interface of now: [[holder]] and its vtable inside the image, or NULL. */
static void **cvo_menu_slot_find(void) {
    void *holder = NULL, *ui = NULL, *vtable = NULL;
    if (!read_local(X4P(CVO_MENU_HOLDER), &holder, 8) || !holder || !read_local(holder, &ui, 8) || !ui ||
        !read_local(ui, &vtable, 8)) {
        return NULL;
    }
    if ((uintptr_t)vtable < (uintptr_t)image || (uintptr_t)vtable >= (uintptr_t)X4P(CVO_IMAGE_SIZE)) {
        return NULL;
    }
    void *fn = NULL;
    void **slot = (void **)vtable + CVO_MENU_SLOT;
    if (!read_local(slot, &fn, 8) || (uintptr_t)fn < (uintptr_t)image ||
        (uintptr_t)fn >= (uintptr_t)X4P(CVO_IMAGE_SIZE)) {
        return NULL;
    }
    cvo_menu_vtable_rva = X4R((uintptr_t)vtable);
    return slot;
}
static int cvo_screen_install(void) {
    void **dialog = (void **)(X4P(CVO_DIALOG_VTABLE) + 8u * CVO_DIALOG_SLOT);
    cvo_dialog_original = (cvo_dialog_fn)*dialog;
    if (!cvo_slot_swap(dialog, (void *)cvo_dialog_original, (void *)cvo_dialog_start)) {
        return 0;
    }
    cvo_dialog_installed = 1;
    void **menu = cvo_menu_slot_find();
    if (menu) {
        cvo_menu_original = (cvo_menu_fn)*menu;
        if (cvo_slot_swap(menu, (void *)cvo_menu_original, (void *)cvo_menu_open)) {
            cvo_menu_slot_at = menu;
            cvo_menu_installed = 1;
        }
    }
    return 1;
}
static void cvo_screen_restore(void) {
    if (cvo_menu_installed &&
        cvo_slot_swap(cvo_menu_slot_at, (void *)cvo_menu_open, (void *)cvo_menu_original)) {
        cvo_menu_installed = 0;
    }
    if (cvo_dialog_installed && cvo_slot_swap((void **)(X4P(CVO_DIALOG_VTABLE) + 8u * CVO_DIALOG_SLOT),
                                              (void *)cvo_dialog_start, (void *)cvo_dialog_original)) {
        cvo_dialog_installed = 0;
    }
}
static int cvo_screen_intact(void) {
    return (!cvo_dialog_installed ||
            *(void **)(X4P(CVO_DIALOG_VTABLE) + 8u * CVO_DIALOG_SLOT) == (void *)cvo_dialog_start) &&
           (!cvo_menu_installed || *cvo_menu_slot_at == (void *)cvo_menu_open);
}

/* ---- Arm, check, restore ---- */

static void cvo_restore(void) {
    cvc_restore();
    cvo_screen_restore();
    cvo_restore_at(image);
    cvo_armed = 0;
}
static int uimis_conv_state(int *state, int *current);
static int cvo_arm(void) {
    if (cvo_armed) {
        return 1;
    }
    if (stats.issued) {
        cvo_why = "late";
        return 0;
    } /* before the first tick, as every module the probe arms */
    if (!mpp_armed) {
        cvo_why = "needs_missions_per_player";
        return 0;
    }
    if (!(uirep_families & UIREP_FAMILY_CONVERSATION)) {
        cvo_why = "needs_conversation_family";
        return 0;
    }
    if (!cvo_pins(image, (uintptr_t)image)) {
        cvo_why = "pins";
        return 0;
    }
    if (!cvo_screen_pins(image, (uintptr_t)image)) {
        cvo_why = "screen_pins";
        return 0;
    }
    if (!cvo_install_at(image)) {
        cvo_why = "install";
        return 0;
    }
    if (!cvo_screen_install()) {
        cvo_restore_at(image);
        cvo_why = "screen_install";
        return 0;
    }
    cvo_state = uimis_conv_state;
    cvo_owner = 0;
    cvo_owner_tick = 0;
    cvo_owner_left_idle = 0;
    cvo_owner_grace = CVO_GRACE;
    cvo_again = 0;
    cvo_taken = cvo_busy = cvo_released = cvo_expired = cvo_dispatches = cvo_scoped = cvo_inside =
            cvo_unscoped = cvo_leave_failed = cvo_refused = 0;
    cvo_dialogs_shown = cvo_dialogs_hidden = cvo_menus_shown = cvo_menus_hidden = 0;
    cvc_install(); /* a menu opened on one client cancels nobody else's conversation */
    cvo_why = "-";
    cvo_armed = 1;
    return 1;
}
/* 1 while the four dispatch slots are ours (asked once per tick with the frame). */
static int cvo_check(void) {
    if (!cvo_armed) {
        return 1;
    }
    if (cvo_installed && cvo_intact_at(image) && cvo_screen_intact() && cvc_intact()) {
        return 1;
    }
    cvo_why = "slot_changed";
    return 0;
}

/* ---- Hot join ---- */

/* "v3|owner:tick:left_idle:ended:ended_tick:grace". Read too: "v2|..." with the grace CVO_GRACE, and
 * "v1|owner:tick:left_idle" with nothing ended. */
static int cvo_join_state(char *out, size_t cap) {
    int n = snprintf(out, cap, "v3|%u:%llu:%d:%u:%llu:%u", cvo_owner, (unsigned long long)cvo_owner_tick,
                     cvo_owner_left_idle, cvo_ended, (unsigned long long)cvo_ended_tick, cvo_owner_grace);
    return n > 0 && (size_t)n < cap ? n : 0;
}
static int cvo_join_restore(const char *text, size_t length) {
    char copy[64];
    unsigned owner = 0, left = 0, ended = 0, grace = CVO_GRACE;
    unsigned long long tick = 0, ended_tick = 0;
    char end = 0;
    if (!cvo_armed || length < 4 || length >= sizeof(copy)) {
        return 0;
    }
    memcpy(copy, text, length);
    copy[length] = 0;
    if (!strncmp(copy, "v3|", 3)) {
        if (sscanf(copy, "v3|%u:%llu:%u:%u:%llu:%u%c", &owner, &tick, &left, &ended, &ended_tick, &grace,
                   &end) != 6 ||
            ended > PILOT_SLOTS || (grace != CVO_GRACE && grace != CVO_ANSWER_GRACE)) {
            return 0;
        }
    } else if (!strncmp(copy, "v2|", 3)) {
        if (sscanf(copy, "v2|%u:%llu:%u:%u:%llu%c", &owner, &tick, &left, &ended, &ended_tick, &end) != 5 ||
            ended > PILOT_SLOTS) {
            return 0;
        }
    } else if (sscanf(copy, "v1|%u:%llu:%u%c", &owner, &tick, &left, &end) != 3) {
        return 0;
    }
    if (owner > PILOT_SLOTS || left > 1) {
        return 0;
    }
    cvo_owner = owner;
    cvo_owner_tick = tick;
    cvo_owner_left_idle = (int)left;
    cvo_ended = ended;
    cvo_ended_tick = ended_tick;
    cvo_owner_grace = grace;
    return 1;
}

/* ---- Status ---- */

/* The CONVERSATION_OWNER row; the length, 0 when it does not fit. Bots parse it: keys and order stay. */
static int cvo_status(char *out, size_t cap) {
    int state = -1, current = 0;
    if (cvo_state) {
        cvo_state(&state, &current);
    }
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", cvo_armed);
    status_text(&row, "why", cvo_why);
    status_uint(&row, "owner", cvo_owner);
    status_u64(&row, "since", cvo_owner_tick);
    status_int(&row, "left_idle", cvo_owner_left_idle);
    status_key(&row, "manager");
    status_append_int(&row, state);
    status_append_text(&row, ".");
    status_append_int(&row, current);
    status_i64(&row, "taken", cvo_taken);
    status_i64(&row, "busy", cvo_busy);
    status_i64(&row, "released", cvo_released);
    status_i64(&row, "expired", cvo_expired);
    status_i64(&row, "refused", cvo_refused);
    status_i64(&row, "dispatches", cvo_dispatches);
    status_i64(&row, "scoped", cvo_scoped);
    status_i64(&row, "inside", cvo_inside);
    status_i64(&row, "unscoped", cvo_unscoped);
    status_i64(&row, "leave_failed", cvo_leave_failed);
    status_key(&row, "screen");
    status_append_int(&row, cvo_dialog_installed);
    status_append_text(&row, ":");
    status_append_text(&row, cvo_menu_installed ? "menu" : "menu_absent");
    status_key(&row, "dialogs");
    status_append_i64(&row, cvo_dialogs_shown);
    status_append_text(&row, "/");
    status_append_i64(&row, cvo_dialogs_hidden);
    status_key(&row, "menus");
    status_append_i64(&row, cvo_menus_shown);
    status_append_text(&row, "/");
    status_append_i64(&row, cvo_menus_hidden);
    status_hex_u64(&row, "menu_vtable", cvo_menu_vtable_rva);
    status_key(&row, "cancel");
    status_append_int(&row, cvc_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, cvc_kept);
    status_append_text(&row, "/");
    status_append_i64(&row, cvc_refused);
    status_append_text(&row, "/");
    status_append_i64(&row, cvc_passed);
    status_append_text(&row, ":");
    status_append_text(&row, cvc_why);
    status_key(&row, "ends");
    status_append_int(&row, cvo_ends_on);
    status_append_text(&row, "/");
    status_append_uint(&row, cvo_ended);
    status_append_text(&row, "/");
    status_append_u64(&row, cvo_ended_tick);
    status_append_text(&row, "/");
    status_append_i64(&row, cvo_ended_dispatches);
    status_uint(&row, "grace", cvo_owner_grace);
    status_i64(&row, "again", cvo_again);
    return status_end(&row);
}

/* ---- Conversation ends ---- */

/* gate.conversation_ends(1): after gate.conversation_owner(1), before the first tick. */
static int cvo_ends_arm(void) {
    if (!cvo_armed || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    cvo_ended = 0;
    cvo_ended_dispatches = 0;
    cvo_ends_on = 1;
    return 1;
}
