/* Leave: the gate stops before X4 ends the game, and the relay hears that a player left or is busy.
 * Quit and Exit to main menu tear the world down over the next frames; a gate step on that world crashes X4.
 * The frame hook asks first, so the gate stops while the world is whole or the moment it went.
 * Turn on: always on in a session, no switch. The relay messages need wire version 3.
 * Limits: a relay of an earlier release ignores both messages. A sealed wire sends no NGBUSY.
 * History: docs/native/history/leave.md */

/* How it works.
 * X4 is asked to end the game when its running module's state is 2 or 3.
 * The world has gone when X4's teardown flag was seen or g_Universe changed.
 * Either way the gate stops before anything of it touches the world; an EXIT_NOTE what=left line says which.
 * A gate that stopped never reports again, so it tells the relay NGLEAVE.
 * The relay then drops the slot at once instead of after its stall drop. */

/* Entry points.
 *   leave_due()                 core/gate.c frame hook, before anything else: 1 = X4 ends the game, stop
 *   leave_watch()               presentation/render/render_midstep.h, the main thread's frame wait: X4's
 *                               teardown
 *   leave_tell(reason)          core/gate.c finish(), and determinism/physics/mass_traffic.h after the window
 *                               went: NGLEAVE to the relay, once per process
 *   leave_busy_tell(tick, ms)   diagnostics/watches/step_watch.h, its thread: NGBUSY while a step runs
 *                               long */

/* Switches and status.
 *   No switch. Stop reason: LEAVE_STOP_REASON (the same as a closed window). */

#pragma once

/* ---- X4's game client and the state ---- */

#define LEAVE_STOP_REASON 6u
#define LEAVE_COPIES 3u
#define LEAVE_CLIENT 0x6cf1520u /* X4::GameClient * */
#define LEAVE_MODULE 0x2a0u /* the running module */
#define LEAVE_STATE 0x70u /* the module's state: 2 ended, 3 ended with what comes next named */
#define LEAVE_QUIT_MODULE 0xef38d0u /* U::QuitModuleAction: the three offsets above, in code */
#define LEAVE_UNIVERSE 0x3d198f8u /* g_Universe */
/* From LEAVE_QUIT_MODULE+7, after mov rax,[rip+d32]: mov rcx,[rax+0x2a0]; mov al,1; test rcx,rcx; je +7; mov
 * dword [rcx+0x70],2; ret. */
static const unsigned char leave_shape[22] = {0x48, 0x8b, 0x88, 0xa0, 0x02, 0x00, 0x00, 0xb0,
                                              0x01, 0x48, 0x85, 0xc9, 0x74, 0x07, 0xc7, 0x41,
                                              0x70, 0x02, 0x00, 0x00, 0x00, 0xc3};
/* 0 not looked yet, 1 X4's code is the expected one, -1 it is not: the fallback alone. */
static int leave_pin;
static volatile LONG leave_went, leave_told;
static void *leave_universe; /* g_Universe at the session's first frames */
static int gate_wire_send(const char *data, size_t n);
static int gate_wire_sealed(void); /* core/net/wire_crypto_gate.h: sealed datagrams, one thread's */

/* ---- Is the game ending ---- */

static int leave_playing(void) {
    return stats.active && stats.issued && image && !(boot_mode && boot_phase < 3);
}
static int leave_pinned(void) {
    if (!leave_pin) {
        unsigned char now[7 + sizeof(leave_shape)];
        int32_t d = 0;
        leave_pin = -1;
        if (read_local(X4P(LEAVE_QUIT_MODULE), now, sizeof(now)) && !memcmp(now, "\x48\x8b\x05", 3) &&
            !memcmp(now + 7, leave_shape, sizeof(leave_shape))) {
            memcpy(&d, now + 3, 4);
            if (d == X4D(LEAVE_CLIENT, LEAVE_QUIT_MODULE + 7u)) {
                leave_pin = 1;
            }
        }
    }
    return leave_pin > 0;
}
/* The running module's state, 0 when it cannot be read. */
static unsigned leave_state(void) {
    unsigned char *client = NULL, *module = NULL;
    uint32_t state = 0;
    if (!leave_pinned() || !read_local(X4P(LEAVE_CLIENT), &client, 8) || !client ||
        !read_local(client + LEAVE_MODULE, &module, 8) || !module ||
        !read_local(module + LEAVE_STATE, &state, 4)) {
        return 0;
    }
    return state;
}
/* The main thread's frame wait (presentation/render/render_midstep.h rmid_wait): X4's teardown flag is down
 * again when the frame ends. */
static void leave_watch(void) {
    if (!leave_went && leave_playing() && mt_world_going()) {
        InterlockedExchange(&leave_went, 1);
    }
}
/* The frame hook, first: 1 X4 ends the game, or has ended it. */
static int leave_due(void) {
    if (!leave_playing()) {
        return 0;
    }
    void *universe = NULL;
    if (!read_local(X4P(LEAVE_UNIVERSE), &universe, 8)) {
        universe = leave_universe;
    }
    if (!leave_universe) {
        leave_universe = universe;
    }
    const int gone = leave_went || mt_world_going() || universe != leave_universe;
    const unsigned state = leave_state();
    if (!gone && state != 2u && state != 3u) {
        return 0;
    }
    InterlockedExchange(&crash_note_left, 1);
    char line[160];
    const int n = snprintf(line, sizeof(line),
                           "[X4LAN] NATIVE_GATE EXIT_NOTE what=left tick=%llu state=%u world=%s\r\n",
                           (unsigned long long)stats.issued, state, gone ? "gone" : "whole");
    if (n > 0 && (size_t)n < sizeof(line)) {
        crash_note_write(line, n);
    }
    return 1;
}

/* ---- Telling the relay ---- */

/* finish() (any thread, the gate still active) and the shutdown's wait (main thread): once per process.
 * NGLEAVE|1|<token>|<slot>|<reason>, LEAVE_COPIES times. */
static void leave_tell(unsigned reason) {
    if (!leave_playing() || portable_wire_enabled || gd_enabled || wire_version < 3 ||
        connection == INVALID_SOCKET) {
        return;
    }
    if (gate_wire_sealed() && GetCurrentThreadId() != main_thread) {
        return; /* the seal's counter is the main thread's */
    }
    if (InterlockedExchange(&leave_told, 1)) {
        return;
    }
    char text[96];
    const int n = snprintf(text, sizeof(text), "NGLEAVE|1|%s|%u|%u", secret, stats.slot, reason);
    if (n <= 0 || (size_t)n >= sizeof(text)) {
        return;
    }
    for (unsigned i = 0; i < LEAVE_COPIES; i++) {
        gate_wire_send(text, (size_t)n);
    }
}
/* A long step (the step watch's thread): NGBUSY|1|<token>|<slot>|<tick>|<ms>, so the relay holds this slot
 * past its stall drop. The unsealed wire only, and never once the gate left. 1 sent. */
static volatile LONG64 leave_busy_sent;
static int leave_busy_tell(uint64_t tick, uint64_t ms) {
    if (!leave_playing() || portable_wire_enabled || gd_enabled || wire_version < 3 ||
        connection == INVALID_SOCKET) {
        return 0;
    }
    if (gate_wire_sealed() || InterlockedCompareExchange(&leave_told, 0, 0)) {
        return 0;
    }
    char text[96];
    const int n = snprintf(text, sizeof(text), "NGBUSY|1|%s|%u|%llu|%llu", secret, stats.slot,
                           (unsigned long long)tick, (unsigned long long)ms);
    if (n <= 0 || (size_t)n >= sizeof(text) || send(connection, text, n, 0) != n) {
        return 0;
    }
    InterlockedIncrement64(&leave_busy_sent);
    return 1;
}
