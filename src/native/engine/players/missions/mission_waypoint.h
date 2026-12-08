/* Mission waypoint: in a script frame, player.activemissionwaypoint is that player's simulation waypoint.
 * X4 keeps the waypoint of the mission a client shows, so a script comparing with it ran on one PC only.
 * Inside a simulation script frame the property answers from a record the gate computes with X4's own steps.
 * Turn on: native_gate_mission_waypoint (on by default; needs native_gate_missions_per_player).
 * Limits: off in mixed Windows/Linux games (no Linux twin). Refreshed every 30 ticks or at a mission change.
 * History: docs/native/history/mission_waypoint.md */

/* How it works.
 * The property's call of X4's record reader jumps to amw_record. Inside a script frame of the simulation it
 * answers a record holding the waypoint of the frame's player: slot k inside slot k's scope, else slot 1.
 * The slots' pass computes each slot's waypoint with X4's own copy, route and free steps, from that player's
 * position. Everything else gets X4's record, so the HUD and the map show this client's own course. */

/* Entry points (Lua method in players/missions/lua/mission_waypoint_lua.h; other callers named).
 *   amw_install()          gate.mpp_waypoint(1): the probe, after missions per player
 *   amw_pass(tick)         players/slots/pilot_slots.h: the slots' pass, frame thread, no scope open
 *   amw_record(manager)    called by X4: the patched call in player.activemissionwaypoint
 *   amw_restore()          players/missions/mission_owners.h mpp_restore_hook: at the session's end
 *   amw_status(out, cap)   players/missions/mission_owners.h: the " waypoint=" part of the MPP status row */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_mission_waypoint      on by default; set off for mixed Windows/Linux games
 *   native_gate_missions_per_player   needed: the frame's player and the slots' active missions are its
 *   No stop reason: when a pin or the patch fails the module stays off and amw_why says why.
 *   Status: amw_status, part of the MPP row; tools parse its keys. */

/* ---- X4 code we use (9.00): the patched call, the pins, the record's layout ---- */

#define AMW_SITE 0xcd7f85u /* the property's call of the record reader */
#define AMW_SITE_PIN 0xcd7f7eu /* the pinned bytes around that call */
#define AMW_SITE_SIZE 0x2bu
#define AMW_SITE_SHA "3ba6568a283b83edb98483b76f9d5070ed76bb9b1d4a0ed49b6ff19a2156bca8"
#define AMW_RECORD_FN 0x5ea3c0u /* the manager's active mission's guidance record, or NULL */
#define AMW_RECORD_SIZE 0x26u
#define AMW_RECORD_SHA "3e2c4d64296ead9c04a30477814ef7b6904d30ae48a1a81e7d54572214064864"
#define AMW_UPDATE 0x113cbd0u /* the manager's guidance update: the entry, the copy, the route, the free */
#define AMW_UPDATE_SIZE 0x81u
#define AMW_UPDATE_SHA "e94662cf07045b98efa7999c2568a20e29e71b558eef3b7eeb8e527d5060b435"
#define AMW_COPY 0x1143850u /* guidance record copy: (destination, source) */
#define AMW_COPY_SIZE 0x29u
#define AMW_COPY_SHA "ac431b089d46e7b9f54282fdef139ac8039777ce62203d4cb6f2bed68f6506dd"
#define AMW_ROUTE 0x11461c0u /* the route of a record from X4's player: (record) */
#define AMW_ROUTE_SIZE 0x40u
#define AMW_ROUTE_SHA "cbfffa1465ac92a755c53fc80d290614ddf7290cc1a307e4219af35813febde9"
#define AMW_FREE 0x114acb0u /* guidance record destructor: (record) */
#define AMW_FREE_SIZE 0x20u
#define AMW_FREE_SHA "091e76753da3478608188bf68b395eb840b4dd4e3dacfa053fbb524efb24ca95"
#define AMW_ENTRY_TARGETS 0x2c0u   /* a mission entry's targets, the update's source */
#define AMW_RECORD_WAYPOINT 0x120u /* the waypoint's ID in a guidance record */
#define AMW_RECORD_BYTES 0x400u    /* our record: X4's update keeps its copy in a smaller frame */
#define AMW_PERIOD 30u             /* ticks between two refreshes of a slot (X4's own timer: 150) */
#define AMW_PHASE 7u
typedef void *(*amw_record_fn)(void *manager);
typedef void (*amw_copy_fn)(void *destination, const void *source);
typedef void (*amw_record_op)(void *record);

/* ---- State ---- */

/* The patch: written on the UI thread at install and restore. */
static int amw_installed;
static const char *amw_why = "off";
static unsigned char *amw_page;
static unsigned char amw_patched[5], amw_original_call[5];
/* Each slot's waypoint: the slots' pass writes, the property's call reads, both on the frame thread. */
static uint64_t
        amw_id[PILOT_SLOTS + 1]; /* slot k's waypoint (its runtime ID, as X4's record holds it), 0 none */
static uint64_t amw_mission[PILOT_SLOTS + 1]; /* the simulation mission it was computed for */
static int amw_known[PILOT_SLOTS + 1];
static unsigned char amw_answer[AMW_RECORD_BYTES]
        __attribute__((aligned(16))); /* the record a read returns */
static unsigned char amw_work[AMW_RECORD_BYTES]
        __attribute__((aligned(16))); /* the record a refresh computes */
/* Counters of the status row: interlocked, any thread. */
static volatile LONG64 amw_answered, amw_native, amw_none, amw_refreshes, amw_refused;
/* Tests' stand-ins for X4's functions and for the frame rule. */
static amw_record_fn amw_original_test;
static amw_copy_fn amw_copy_test;
static amw_record_op amw_route_test, amw_free_test;
static int amw_frame_test = -1; /* >= 0: the frame rule's answer */

/* ---- The frame rule ---- */

/* The frame's player: 0 not a simulation script frame (X4's own record), else the slot whose waypoint answers. */
static unsigned amw_frame_slot(void) {
    if (amw_frame_test >= 0) {
        return (unsigned)amw_frame_test;
    }
    if (!amw_installed || !mpp_armed || !script_rng_current || pres_open || !pslot_frame_thread()) {
        return 0;
    }
    const unsigned s = pstk_scope_slot >= 2 && pstk_scope_slot <= PILOT_SLOTS ? pstk_scope_slot : 1u;
    return amw_known[s]
                   ? s
                   : 0; /* before the slot's first refresh (a session of one player: never) X4's own record */
}
/* The property's call: slot k's simulation waypoint in a record of the reader's shape.
 * The property finds the component itself and answers null when it is gone. */
static void *amw_dispatch(void *manager) {
    const unsigned s = amw_frame_slot();
    if (!s) {
        InterlockedIncrement64(&amw_native);
        return (amw_original_test ? amw_original_test : (amw_record_fn)(void *)(X4P(AMW_RECORD_FN)))(manager);
    }
    InterlockedIncrement64(&amw_answered);
    const uint64_t id = s <= PILOT_SLOTS ? amw_id[s] : 0;
    if (!id) {
        InterlockedIncrement64(&amw_none);
        return NULL;
    }
    memset(amw_answer, 0, AMW_RECORD_BYTES);
    const uint32_t valid = 1;
    memcpy(amw_answer, &valid, 4);
    memcpy(amw_answer + AMW_RECORD_WAYPOINT, &id, 8);
    return amw_answer;
}
/* The page's jump lands here: one fixed address for X4's call. */
__attribute__((noinline)) static void *amw_record(void *manager) {
    return amw_dispatch(manager);
}

/* ---- One slot's waypoint ---- */

/* The manager's mission entry with this ID, NULL none. */
static unsigned char *amw_entry(unsigned char *m, uint64_t id) {
    unsigned char *begin = NULL, *end = NULL;
    if (!m || !id || !sample_read(m + UIMIS_MISSIONS, &begin, 8) ||
        !sample_read(m + UIMIS_MISSIONS + 8, &end, 8) || !begin || end < begin) {
        return NULL;
    }
    size_t n = (size_t)(end - begin) / UIMIS_MISSION_SIZE;
    if (n > MPP_MISSIONS_MAX) {
        return NULL;
    }
    for (size_t i = 0; i < n; i++) {
        uint64_t at = 0;
        if (!sample_read(begin + i * UIMIS_MISSION_SIZE, &at, 8)) {
            return NULL;
        }
        if (at == id) {
            return begin + i * UIMIS_MISSION_SIZE;
        }
    }
    return NULL;
}
/* X4's update steps for one entry, into amw_work, from X4's player as it is now: the waypoint's ID (0 none). */
static uint64_t amw_compute(unsigned char *entry) {
    amw_copy_fn copy = amw_copy_test ? amw_copy_test : (amw_copy_fn)(void *)(X4P(AMW_COPY));
    amw_record_op route = amw_route_test ? amw_route_test : (amw_record_op)(void *)(X4P(AMW_ROUTE));
    amw_record_op release = amw_free_test ? amw_free_test : (amw_record_op)(void *)(X4P(AMW_FREE));
    uint64_t id = 0;
    memset(amw_work, 0, AMW_RECORD_BYTES);
    copy(amw_work, entry + AMW_ENTRY_TARGETS);
    route(amw_work);
    memcpy(&id, amw_work + AMW_RECORD_WAYPOINT, 8);
    release(amw_work);
    return id;
}
/* The slots' pass: every slot's waypoint at its phase, or when its simulation active mission changed.
 * Slot 1 from X4's own player; slot k inside slot k's scope, where X4's player is slot k's. */
static void amw_pass(uint64_t tick) {
    unsigned char *m;
    if (!amw_installed || !mpp_armed || pstk_scope_slot || mpp_active_open || pres_open || mpp_a1_open ||
        !pslot_frame_thread() || !(m = uimis_manager(UIMIS_MISSION_MANAGER))) {
        return;
    }
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        if ((k >= 2 && !pslots[k].player) || (k == 1 && !mpp_a1_known)) {
            continue; /* slot 1's once the first frame learnt it */
        }
        const uint64_t mission = k == 1 ? mpp_active[1] : mpp_active[k];
        if (amw_known[k] && mission == amw_mission[k] && tick % AMW_PERIOD != AMW_PHASE) {
            continue;
        }
        unsigned char *entry = amw_entry(m, mission);
        if (!entry) {
            amw_id[k] = 0;
            amw_mission[k] = mission;
            amw_known[k] = 1;
            continue;
        }
        if (k >= 2 && !pslot_enter(k)) {
            InterlockedIncrement64(&amw_refused);
            continue;
        }
        const uint64_t id = amw_compute(entry);
        if (k >= 2) {
            pslot_leave(k);
        }
        amw_id[k] = id;
        amw_mission[k] = mission;
        amw_known[k] = 1;
        InterlockedIncrement64(&amw_refreshes);
    }
}

/* ---- Install and restore ---- */

/* X4's code as pinned, and the site still calls the record reader. */
static int amw_pins(void) {
    if (!image || !hash_ok(X4P(AMW_SITE_PIN), AMW_SITE_SIZE, AMW_SITE_SHA) ||
        !hash_ok(X4P(AMW_RECORD_FN), AMW_RECORD_SIZE, AMW_RECORD_SHA) ||
        !hash_ok(X4P(AMW_UPDATE), AMW_UPDATE_SIZE, AMW_UPDATE_SHA) ||
        !hash_ok(X4P(AMW_COPY), AMW_COPY_SIZE, AMW_COPY_SHA) ||
        !hash_ok(X4P(AMW_ROUTE), AMW_ROUTE_SIZE, AMW_ROUTE_SHA) ||
        !hash_ok(X4P(AMW_FREE), AMW_FREE_SIZE, AMW_FREE_SHA)) {
        return 0;
    }
    int32_t rel = 0;
    if (X4P(AMW_SITE)[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, X4P(AMW_SITE) + 1, 4);
    return X4REL(AMW_SITE + 5u, rel) == AMW_RECORD_FN;
}
/* A page within a 32-bit call's reach of the site, for the jump to amw_record. */
static unsigned char *amw_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(AMW_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(AMW_SITE));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n); /* determinism/attention/view_points/view_points.h */
/* Points the property's call at the page; 1 when the call is ours, else 0 and amw_why. */
static int amw_install(void) {
    if (amw_installed) {
        return 1;
    }
    if (!amw_pins()) {
        amw_why = "pins";
        return 0;
    }
    if (!amw_page && !(amw_page = amw_alloc_page())) {
        amw_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(amw_page, 0x1000, PAGE_READWRITE, &old)) {
        amw_why = "page";
        return 0;
    }
    memset(amw_page, 0xcc, 0x1000);
    const void *target = (const void *)amw_record;
    amw_page[0] = 0x48;
    amw_page[1] = 0xb8;
    memcpy(amw_page + 2, &target, 8);
    amw_page[10] = 0xff;
    amw_page[11] = 0xe0; /* mov rax,amw_record; jmp rax */
    if (!VirtualProtect(amw_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        amw_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), amw_page, 0x1000);
    memcpy(amw_original_call, X4P(AMW_SITE), 5);
    const int32_t rel = (int32_t)((intptr_t)amw_page - (intptr_t)(X4P(AMW_SITE) + 5));
    amw_patched[0] = 0xe8;
    memcpy(amw_patched + 1, &rel, 4);
    memset(amw_id, 0, sizeof(amw_id));
    memset(amw_mission, 0, sizeof(amw_mission));
    memset(amw_known, 0, sizeof(amw_known));
    amw_answered = amw_native = amw_none = amw_refreshes = amw_refused = 0;
    if (!view_cas_bytes(AMW_SITE, amw_original_call, amw_patched, 5)) {
        amw_why = "site";
        return 0;
    }
    amw_installed = 1;
    amw_why = "-";
    return 1;
}
/* X4's call back; amw_why says "restore" when the bytes were not ours any more. */
static void amw_restore(void) {
    if (amw_installed && view_cas_bytes(AMW_SITE, amw_patched, amw_original_call, 5)) {
        amw_installed = 0;
        amw_why = "off";
    } else if (amw_installed) {
        amw_why = "restore";
    }
}

/* ---- Status ---- */

/* " waypoint=installed/answered/native/none/refreshes/refused/why", appended to the MPP row. */
static int amw_status(char *out, size_t cap) {
    status_row row = status_continue(out, cap);
    status_key(&row, "waypoint");
    status_append_int(&row, amw_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, amw_answered);
    status_append_text(&row, "/");
    status_append_i64(&row, amw_native);
    status_append_text(&row, "/");
    status_append_i64(&row, amw_none);
    status_append_text(&row, "/");
    status_append_i64(&row, amw_refreshes);
    status_append_text(&row, "/");
    status_append_i64(&row, amw_refused);
    status_append_text(&row, "/");
    status_append_text(&row, amw_why);
    return status_length(&row);
}
