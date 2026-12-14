/* Dock store: a docked ship with any player aboard stays on its pad, as X4 keeps player 1's.
 * X4 clears a pad by moving the docked ship into the station's storage, but first asks a rule that knows
 * only its one player. Nine calls of that rule go through ours: X4's answer, then "no" for a ship with any
 * player aboard, for the pad a player on foot stands on, and in the pad search for a ship a player flew last.
 * On in every session: native_gate_dock_store (simulation, every PC alike; Windows gate). Stop reason 233.
 * History: docs/native/history/dock_store.md */

#ifndef X4MP_RUST_DOCK_STORE /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named).
 *   dks_arm(observe)                 gate.dock_store: UI thread, before the snapshot load and the first step
 *   dks_rule_any(container, ship)    called by X4 at seven of the nine calls, on the simulation thread
 *   dks_rule_pick(container, ship)   called by X4 at the two pad searches
 *   dks_check()                      every gate tick: the nine calls are still ours, else stop 233
 *   dks_uninstall()                  at the stop: X4's calls back
 *   dks_status(out, capacity)        gate.dock_store_status: the DOCK_STORE row
 * The gate.* methods are in determinism/flight/lua/dock_store_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_dock_store   true (default; needs native_gate_pilot_slots) | 'observe': count, X4's answer
 * Stop reason 233 (DKS_STOP_REASON): a patched call changed under us (check=site_lost).
 * Status DOCK_STORE: calls, X4's "may" answers, refusals by reason and slot, the first and last refusal. */

#include "determinism/flight/dock_store/types.h"
#include "determinism/flight/dock_store/c_kept.h"

/* ---- State ---- */

/* Set on the UI thread at arm and stop. */
static int dks_installed, dks_observe;
/* Why the arming or the restore failed; why the tick check failed (main thread). */
static const char *dks_why = "-", *dks_check_why = "-";
/* The page near the image with the two trampolines, and the five bytes written at each call. */
static unsigned char *dks_page;
static unsigned char dks_patched[DKS_SITES][5];
#include "determinism/flight/dock_store/c_shared.h"
/* Interlocked counters; the first and the last refusal (simulation thread). */
static volatile LONG64 dks_calls, dks_allowed, dks_refused[DKS_WHYS], dks_slots[DKS_SLOT_ROWS];
static dks_refusal dks_first, dks_last;

/* ---- Players and ships ---- */

static unsigned char *dks_player(unsigned k) {
    if (dks_player_test) {
        return dks_player_test(k);
    }
    return k == 1 ? pslot_p1 : pslots[k].player;
}
static unsigned char *dks_fpc(unsigned k) {
    return k < 2 ? NULL : dks_fpc_test ? dks_fpc_test(k) : pfslot_walking_fpc(k);
}
static uint64_t dks_id(const unsigned char *p) {
    uint64_t id = 0;
    if (p) {
        read_local(p + 8, &id, 8);
    }
    return id;
}
/* Player k is in the ship: the ship is one of its parents. */
static int dks_in(unsigned k, const unsigned char *ship) {
    unsigned char *at = dks_player(k);
    for (unsigned depth = 0; at && depth < DKS_DEPTH; depth++) {
        if (!read_local(at + 0x70, &at, 8)) {
            return 0;
        }
        if (at == ship) {
            return 1;
        }
    }
    return 0;
}
/* Slot k on foot where the ship's pad would move it. */
static int dks_on_pad(unsigned k, const unsigned char *ship) {
    unsigned char *fpc = dks_fpc(k), *bay = NULL, *area = NULL, flags = 0;
    uint64_t id = 0;
    return fpc && x4_component_read_parent_at(ship, &bay, 8) && bay &&
           read_local(fpc + DKS_FPC_AREA_ID, &id, 8) && id && id == dks_id(bay) &&
           read_local(fpc + DKS_FPC_AREA, &area, 8) && area && read_local(area + DKS_AREA_FLAGS, &flags, 1) &&
           (flags & 0x10);
}
/* The ship player k flew last. */
static int dks_flew(unsigned k, uint64_t ship) {
    uint64_t id = 0;
    const unsigned char *player = dks_player(k);
    if (!ship || !player) {
        return 0;
    }
    if (read_local(player + DKS_PLAYER_LAST, &id, 8) && id == ship) {
        return 1;
    }
    return k >= 2 && pslots[k].ship && pslots[k].runtime == ship;
}
/* The player for whom the ship stays (0 none), and why. */
static unsigned dks_keeper(const unsigned char *ship, int pick, unsigned *why) {
    const uint64_t id = dks_id(ship);
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        if (dks_in(k, ship)) {
            *why = DKS_ABOARD;
            return k;
        }
        if (dks_on_pad(k, ship)) {
            *why = DKS_PAD;
            return k;
        }
        if (pick && dks_flew(k, id)) {
            *why = DKS_LAST;
            return k;
        }
    }
    return 0;
}

/* ---- The rule ---- */

static unsigned char dks_rule(int pick, void *container, void *ship, unsigned char a, unsigned char b,
                              unsigned char c) {
    const dks_may_fn original = dks_may_test ? dks_may_test : (dks_may_fn)(void *)(X4P(DKS_MAY));
    const unsigned char may = original(container, ship, a, b, c);
    InterlockedIncrement64(&dks_calls);
    if (!may || !dks_installed || !ship) {
        return may;
    }
    InterlockedIncrement64(&dks_allowed);
    unsigned why = 0;
    const unsigned k = dks_keeper((const unsigned char *)ship, pick, &why);
    if (!k) {
        return may;
    }
    InterlockedIncrement64(&dks_refused[why]);
    InterlockedIncrement64(&dks_slots[k]);
    dks_last.why = why;
    dks_last.slot = k;
    dks_last.tick = stats.issued;
    if (!dks_first.slot) {
        dks_first = dks_last;
    }
    return dks_observe ? may : 0;
}
static unsigned char dks_rule_any(void *container, void *ship, unsigned char a, unsigned char b,
                                  unsigned char c) {
    return dks_rule(0, container, ship, a, b, c);
}
static unsigned char dks_rule_pick(void *container, void *ship, unsigned char a, unsigned char b,
                                   unsigned char c) {
    return dks_rule(1, container, ship, a, b, c);
}

/* ---- The page near the image ---- */

/* jmp [rip]; abs64 rule */
static void dks_write_trampoline(unsigned char *p, void *rule) {
    static const unsigned char code[6] = {0xff, 0x25, 0, 0, 0, 0};
    memcpy(p, code, 6);
    memcpy(p + 6, &rule, 8);
}
static unsigned char *dks_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(DKS_MAY)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), DKS_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reachable = 1;
            for (unsigned i = 0; i < DKS_SITES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(dks_sites[i].rva) + 5);
                if (d <= INT32_MIN + 0x10000 || d >= INT32_MAX - 0x10000) {
                    reachable = 0;
                }
            }
            if (reachable) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}

/* ---- Install, check, restore ---- */

static void dks_original(unsigned i, unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)(X4P(DKS_MAY)) - (intptr_t)(X4P(dks_sites[i].rva) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &rel, 4);
}
#include "determinism/flight/dock_store/c_kept_pins.h"
/* The trampolines and the sites (CAS of each call). 0 refused, nothing written. */
static int dks_install(void) {
    if (dks_installed) {
        return 1;
    }
    if (!dks_page) {
        dks_page = dks_alloc_page();
    }
    if (!dks_page) {
        dks_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(dks_page, DKS_PAGE, PAGE_READWRITE, &old)) {
        dks_why = "page";
        return 0;
    }
    memset(dks_page, 0xcc, 64);
    dks_write_trampoline(dks_page, (void *)dks_rule_any);
    dks_write_trampoline(dks_page + DKS_TRAMP, (void *)dks_rule_pick);
    if (!VirtualProtect(dks_page, DKS_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        dks_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), dks_page, DKS_PAGE);
    dks_installed = 1;
    for (unsigned i = 0; i < DKS_SITES; i++) {
        unsigned char original[5];
        dks_original(i, original);
        const int32_t rel = (int32_t)((intptr_t)(dks_page + dks_sites[i].pick * DKS_TRAMP) -
                                      (intptr_t)(X4P(dks_sites[i].rva) + 5));
        dks_patched[i][0] = 0xe8;
        memcpy(dks_patched[i] + 1, &rel, 4);
        if (!view_cas_bytes(dks_sites[i].rva, original, dks_patched[i], 5)) {
            for (unsigned j = 0; j < i; j++) {
                unsigned char o[5];
                dks_original(j, o);
                view_cas_bytes(dks_sites[j].rva, dks_patched[j], o, 5);
            }
            dks_installed = 0;
            dks_why = "site";
            return 0;
        }
    }
    return 1;
}
static void dks_uninstall(void) {
    if (!dks_installed) {
        return;
    }
    dks_installed = 0; /* the rules answer X4's from here on */
    for (unsigned i = 0; i < DKS_SITES; i++) {
        unsigned char original[5];
        dks_original(i, original);
        if (!view_cas_bytes(dks_sites[i].rva, dks_patched[i], original, 5)) {
            dks_why = "restore";
        }
    }
}
/* Every gate tick (core/gate.c, stop 233). */
static int dks_check(void) {
    if (!dks_installed) {
        return 1;
    }
    for (unsigned i = 0; i < DKS_SITES; i++) {
        unsigned char now[5];
        if (!read_local(X4P(dks_sites[i].rva), now, 5) || memcmp(now, dks_patched[i], 5)) {
            if (!strcmp(dks_check_why, "-")) {
                dks_check_why = "site_lost";
            }
            return 0;
        }
    }
    return 1;
}
/* gate.dock_store(observe): before the snapshot load and the first admitted step, on the UI thread; 1 armed. */
static int dks_arm(int observe) {
    if (dks_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        dks_why = "late";
        return 0;
    }
    if (!dks_pins()) {
        dks_why = "pins";
        return 0;
    }
    dks_observe = observe;
    return dks_install();
}

/* ---- Status ---- */

static int dks_status(char *out, size_t capacity) {
    static const char *const whys[DKS_WHYS] = {"aboard", "pad", "last"};
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", dks_installed);
    status_int(&row, "observe", dks_observe);
    status_i64(&row, "calls", dks_calls);
    status_i64(&row, "may", dks_allowed);
    status_key(&row, "refused");
    status_append_i64(&row, dks_refused[DKS_ABOARD]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_refused[DKS_PAD]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_refused[DKS_LAST]);
    status_key(&row, "slots");
    status_append_i64(&row, dks_slots[1]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_slots[2]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_slots[3]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_slots[4]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_slots[5]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_slots[6]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_slots[7]);
    status_append_text(&row, "/");
    status_append_i64(&row, dks_slots[8]);
    status_key(&row, "first");
    status_append_text(&row, dks_first.slot ? whys[dks_first.why] : "-");
    status_append_text(&row, ":");
    status_append_uint(&row, dks_first.slot);
    status_append_text(&row, "@");
    status_append_u64(&row, dks_first.tick);
    status_key(&row, "last");
    status_append_text(&row, dks_last.slot ? whys[dks_last.why] : "-");
    status_append_text(&row, ":");
    status_append_uint(&row, dks_last.slot);
    status_append_text(&row, "@");
    status_append_u64(&row, dks_last.tick);
    status_text(&row, "why", dks_why);
    status_text(&row, "check", dks_check_why);
    return status_end(&row);
}
#else
#include "determinism/flight/dock_store/rust.h"
#endif
