/* HUD events: X4's HUD scripts set up again for a player 2..N on its own screen.
 * X4 tells its HUD about weapon group changes, teleports and the active mission for player 1 only, so a
 * player 2..N's weapon panel showed player 1's guns and its mission panel player 1's mission.
 * The gate raises X4's own events in that client's presentation scope, so the scripts ask again for its ship.
 * Turn on: native_gate_hud_ship_refresh (weapons) and native_gate_missions_per_player (mission); both on.
 * Limits: presentation only, this client only; no Linux twin.
 * History: docs/native/history/hud_events.md */

/* Entry points (callers in core/gate.c; the Lua surface is presentation/ui/lua/hud_events_lua.h).
 *   hudev_raise(kind)              gate.hud_event: the UI replay's HUD watch, slot 2..N's client (UI thread),
 *                                  1 weaponGroupChanged, 2 teleportSucceeded
 *   hudev_mission()                gate.hud_mission: the probe, at the window's start, a joiner's handover,
 *                                  on every client at one tick
 *   hudev_status(out, capacity)    gate.hud_event_status: the probe's HUD_MISSION line */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_hud_ship_refresh      default on: the weapon and ship events
 *   native_gate_missions_per_player   default on: the active mission's events */

/* ---- X4 code this module needs ---- */

#define HUDEV_RAISE 0xb41af0u /* UI::CUIController slot 0x200 (this, &name {text, length}, named) */
#define HUDEV_RAISE_SLOT 0x200u
#define HUDEV_VTABLE 0x2bc07f0u /* UI::CUIController */
#define HUDEV_UI 0x6cf1520u /* +0x3b8 -> -> the CUIController (presentation/ui/mode_tint.h's HUD object) */
#define HUDEV_UI_CELL 0x3b8u
static const struct {
    unsigned rva, size;
    const char *sha;
} hudev_pins_list[] = {
        {HUDEV_RAISE, 0x1fu, "e0d6d7fde318b7c32583ddf1674e05a89599b705ea787131be60ae9203438df8"},
        {0xb39a50u, 0xffu,
         "8898ff23a87de32c3cedb316570c493ecd1959a37334d0688b79e5770cb0bd49"}, /* the queue: name, named flag */
        {0xb384b6u, 0x38u,
         "59a4d4f7a2763be352c7062db90c9faeee1eb9a11ddb727953112aaf1c6f1315"}, /* the UI's frame: named or generic */
        {0xb39970u, 0xdeu,
         "e4a34afc992c686519beabbcba4276f3f3c010303e599c551a0618ba1aba2a3b"}}; /* the event on every contract */
#define HUDEV_PIN_COUNT (sizeof(hudev_pins_list) / sizeof(*hudev_pins_list))

/* ---- The events, and the state (UI thread) ---- */

enum {
    HUDEV_WEAPONS = 1,
    HUDEV_SHIP = 2,
    HUDEV_KINDS = 3
};
static const char *const hudev_names[HUDEV_KINDS] = {NULL, "weaponGroupChanged", "teleportSucceeded"};
typedef struct {
    const char *text;
    size_t length;
} hudev_view;
typedef unsigned char (*hudev_raise_fn)(void *controller, const hudev_view *name, unsigned char named);
static int hudev_checked, hudev_ok;
static const char *hudev_why = "-";
static uint64_t hudev_raised[HUDEV_KINDS], hudev_refused;
static int (*hudev_own_slot_test)(void); /* tests: this client's own slot */
static void *(*hudev_controller_test)(void); /* tests: the UI's controller */

/* ---- Pins and the UI controller ---- */

static int hudev_pins(void) {
    if (!hudev_checked) {
        hudev_checked = 1;
        hudev_ok = image != NULL;
        for (unsigned i = 0; hudev_ok && i < HUDEV_PIN_COUNT; i++) {
            hudev_ok = hash_ok(X4P(hudev_pins_list[i].rva), hudev_pins_list[i].size, hudev_pins_list[i].sha);
        }
    }
    return hudev_ok;
}
/* The UI's controller, if it is X4's class with X4's raise in its slot. */
static void *hudev_controller(void) {
    unsigned char *ui = NULL, *cell = NULL, *controller = NULL, *vtable = NULL;
    void *raise = NULL;
    if (hudev_controller_test) {
        controller = hudev_controller_test();
    } else if (!read_local(X4P(HUDEV_UI), &ui, 8) || !ui || !read_local(ui + HUDEV_UI_CELL, &cell, 8) ||
               !cell || !read_local(cell, &controller, 8)) {
        return NULL;
    }
    if (!controller || !read_local(controller, &vtable, 8) || vtable != X4P(HUDEV_VTABLE) ||
        !read_local(vtable + HUDEV_RAISE_SLOT, &raise, 8) || raise != (void *)X4P(HUDEV_RAISE)) {
        return NULL;
    }
    return controller;
}

/* ---- Weapon and ship events ---- */

static int hudev_refuse(const char *why) {
    hudev_why = why;
    ++hudev_refused;
    return 0;
}
/* 1: the event is in the UI's queue. */
static int hudev_raise(int kind) {
    const int own = hudev_own_slot_test ? hudev_own_slot_test() : (int)stats.slot;
    if (kind <= 0 || kind >= HUDEV_KINDS) {
        return hudev_refuse("kind");
    }
    if (own < 2 || own > (int)PILOT_SLOTS) {
        return hudev_refuse("slot");
    }
    if (GetCurrentThreadId() != ui_thread) {
        return hudev_refuse("thread");
    }
    if (!hudev_pins()) {
        return hudev_refuse("pins");
    }
    void *controller = hudev_controller();
    if (!controller) {
        return hudev_refuse("controller");
    }
    const hudev_view name = {hudev_names[kind], strlen(hudev_names[kind])};
    unsigned char queued = 0;
    __try {
        queued = ((hudev_raise_fn)(void *)X4P(HUDEV_RAISE))(controller, &name, 1);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        hudev_ok = 0;
        return hudev_refuse("fault");
    }
    if (!queued) {
        return hudev_refuse("ui"); /* X4's UI takes no events now (loading) */
    }
    ++hudev_raised[kind];
    hudev_why = "-";
    return 1;
}

/* ---- The active mission ---- */

#define HUDEV_INFO 0x113b5a0u /* mission manager: posts U::MissionInfoUpdateEvent (this, 0, 0) */
#define HUDEV_ALLOCATE 0x14b7140u /* SMem::Allocate(size, -, -, -, alignment) */
#define HUDEV_POST 0x99a3f0u /* EventSource::PostEvent(source, event, time, immediate) */
#define HUDEV_HINT 0x2ba7d00u /* U::MissionObjectiveHintUpdateEvent: its type at slot 1 */
#define HUDEV_HINT_TYPE 0x974e50u
#define HUDEV_HINT_SIZE 0x20u
#define HUDEV_HINT_MISSION 0x18u
static const struct {
    unsigned rva, size;
    const char *sha;
} hudev_mission_pins_list[] = {
        {HUDEV_INFO, 0x1bdu, "8185148af0aca260c0fa2833c00c480592805685ae0a8099a84ddf5691b88e6a"},
        {0x113cde0u, 0x73u,
         "40d1476fb7d255d605ef2ae4eedc9612de9507d50eda20c5a9e77f3295b86044"}, /* X4 makes and posts the hint event */
        {HUDEV_POST, 807u, "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"}};
#define HUDEV_MISSION_PIN_COUNT (sizeof(hudev_mission_pins_list) / sizeof(*hudev_mission_pins_list))
typedef struct {
    void (*info)(void *manager, unsigned char, unsigned char);
    void *(*allocate)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned);
    void (*post)(void *source, void *event, double time, unsigned char immediate);
    int (*now)(double *);
    unsigned char *(*manager)(void);
    int (*enter)(void);
    void (*leave)(void);
} hudev_mission_fns;
static const hudev_mission_fns *hudev_mission_test; /* tests: X4's functions, the manager and the scope */
static int hudev_mission_checked, hudev_mission_ok;
static uint64_t hudev_missions, hudev_mission_shown;
static unsigned char *hudev_mission_manager(void) {
    return uimis_manager(UIMIS_MISSION_MANAGER);
}
static int hudev_mission_pins(void) {
    if (!hudev_mission_checked) {
        hudev_mission_checked = 1;
        hudev_mission_ok = image != NULL;
        for (unsigned i = 0; hudev_mission_ok && i < HUDEV_MISSION_PIN_COUNT; i++) {
            hudev_mission_ok = hash_ok(X4P(hudev_mission_pins_list[i].rva), hudev_mission_pins_list[i].size,
                                       hudev_mission_pins_list[i].sha);
        }
        void *type = NULL;
        if (hudev_mission_ok) {
            hudev_mission_ok =
                    read_local(X4P(HUDEV_HINT) + 8, &type, 8) && type == (void *)X4P(HUDEV_HINT_TYPE);
        }
    }
    return hudev_mission_ok;
}
/* 1: both events were posted. */
static int hudev_mission(void) {
    if (GetCurrentThreadId() != ui_thread) {
        return hudev_refuse("thread");
    }
    if (!hudev_mission_pins()) {
        return hudev_refuse("mission_pins");
    }
    const int own = hudev_own_slot_test ? hudev_own_slot_test() : (int)stats.slot;
    const hudev_mission_fns x4 = {
            (void (*)(void *, unsigned char, unsigned char))(void *)X4P(HUDEV_INFO),
            (void *(*)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned))(void *)X4P(HUDEV_ALLOCATE),
            (void (*)(void *, void *, double, unsigned char))(void *)X4P(HUDEV_POST),
            pnat_time_tls,
            hudev_mission_manager,
            pres_enter,
            pres_leave};
    const hudev_mission_fns *const f = hudev_mission_test ? hudev_mission_test : &x4;
    unsigned char *const m = f->manager();
    double now = 0;
    if (!m || !f->now(&now)) {
        return hudev_refuse("manager");
    }
    if (pstk_scope_slot || pres_open) {
        return hudev_refuse("scope");
    }
    const int scoped = own >= 2 && own <= (int)PILOT_SLOTS && f->enter();
    if (own >= 2 && !scoped) {
        return hudev_refuse("present"); /* not presenting its slot: X4's own mission would be shown again */
    }
    uint64_t id = 0, word = 0, *rng = pres_rng_hold(&word);
    int fault = 0, posted = 0;
    __try {
        (void)sample_read(m + MPP_MGR_ACTIVE, &id, 8);
        f->info(m, 0, 0);
        unsigned char *event = f->allocate(HUDEV_HINT_SIZE, 0, 0, 0, 16u);
        if (event) {
            void *vtable = X4P(HUDEV_HINT);
            memset(event, 0, HUDEV_HINT_SIZE);
            memcpy(event, &vtable, 8);
            memcpy(event + HUDEV_HINT_MISSION, &id, 8);
            f->post(m, event, now, 1);
            posted = 1;
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    pres_rng_back(rng, word);
    if (scoped) {
        f->leave();
    }
    if (fault) {
        hudev_mission_ok = 0;
        return hudev_refuse("mission_fault");
    }
    if (!posted) {
        return hudev_refuse("allocate");
    }
    ++hudev_missions;
    hudev_mission_shown = id;
    hudev_why = "-";
    return 1;
}

/* ---- Status ---- */

static int hudev_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_u64(&row, "weapons", hudev_raised[HUDEV_WEAPONS]);
    status_u64(&row, "ship", hudev_raised[HUDEV_SHIP]);
    status_key(&row, "mission");
    status_append_u64(&row, hudev_missions);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, hudev_mission_shown);
    status_u64(&row, "refused", hudev_refused);
    status_text(&row, "why", hudev_why);
    return status_end(&row);
}
