/* Foot people: the people in a room can be pointed at and clicked by every player on foot.
 * X4 gives a person a click body only while X4's player is on foot, and that is player 1 on every PC.
 * Here the test also says yes while any player 2..N walks, from simulation state, the same on every PC.
 * Turn on: part of native_gate_pilot_foot_bodies (on by default); installed with the bodies' room change.
 * Limits: whom a person greets still asks for X4's player. No stop reason: without the pin X4's test stands.
 * History: docs/native/history/pilot_foot_people.md */

#ifndef X4MP_RUST_PILOT_FOOT_PEOPLE /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * NPC::Move makes a person's click body only while X4's player is on foot. The five bytes after that
 * test become a call to a stub of ours. The stub sets al as those bytes did and ORs in a cell. The cell
 * is 1 while a slot's player walks; it is set before each person's Move. The stub uses al and rcx, which
 * X4's code after it loads again before it reads them. */

/* Entry points.
 *   pfppl_install(on)   players/on_foot/pilot_foot_body.h pfbody_moves_install: at arming and at restore
 *   pfppl_refresh()     determinism/random/move_rng.h mrng_npc: before each person's Move, main thread */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_foot_bodies   on by default; this part is installed with its room change
 *   No stop reason: when the pin differs, X4's own test stands.
 *   Status: people=installed/cell/changes in the bodies' row (pfbody_status). */

#include "players/on_foot/pilot_foot_people/types.h"

/* ---- The patched test in NPC::Move ---- */

#include "players/on_foot/pilot_foot_people/c_shared.h" /* pfppl_original (tests read it) */

/* ---- State (UI thread, at arming and restore) ---- */

/* The site's call to the stub, and the page that holds the stub. The installed flag, the cell and its counter
 * are declared in pilot_foot_body.h: its status row prints them. */
static unsigned char pfppl_patched[5];
static unsigned char *pfppl_page;

/* ---- The stub ---- */

/* sete al; mov rcx,&cell; or al,[rcx]; ret. Al and the zero flag as X4's bytes leave them, cell ORed in. */
static unsigned pfppl_write(unsigned char *p, const volatile unsigned char *cell) {
    const uint64_t at = (uint64_t)(uintptr_t)cell;
    unsigned n = 0;
    p[n++] = 0x0f;
    p[n++] = 0x94;
    p[n++] = 0xc0;
    p[n++] = 0x48;
    p[n++] = 0xb9;
    memcpy(p + n, &at, 8);
    n += 8;
    p[n++] = 0x0a;
    p[n++] = 0x01;
    p[n++] = 0xc3;
    return n;
}

/* ---- Who walks ---- */

/* 1 while any slot 2..N's player walks. */
static int pfppl_walks(void) {
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pfdoor_walker_of(k)) {
            return 1;
        }
    }
    return 0;
}
/* Before each person's Move, on the main thread: the cell from who walks. */
static void pfppl_refresh(void) {
    if (!pfppl_installed || GetCurrentThreadId() != ui_thread) {
        return;
    }
    const unsigned char now = stats.active && pfppl_walks();
    if (now != pfppl_cell) {
        pfppl_cell = now;
        InterlockedIncrement64(&pfppl_changes);
    }
}

/* ---- Install and restore ---- */

/* on: the stub on its page, then the site's call to it. off: X4's five bytes back. */
static void pfppl_install(int on) {
    if (on && !pfppl_installed) {
        DWORD old;
        if (!pnat_base || !hash_ok(X4P(PFPPL_TEST), PFPPL_TEST_SIZE, PFPPL_TEST_SHA) ||
            memcmp(X4B(pnat_base, PFPPL_SITE), pfppl_original, 5)) {
            return;
        }
        if (!pfppl_page && !(pfppl_page = pslot_alloc_page())) {
            return;
        }
        if (!VirtualProtect(pfppl_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
            return;
        }
        (void)pfppl_write(pfppl_page, &pfppl_cell);
        if (!VirtualProtect(pfppl_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &old)) {
            return;
        }
        FlushInstructionCache(GetCurrentProcess(), pfppl_page, PFPPL_STUB_SIZE);
        const int32_t rel = (int32_t)((intptr_t)pfppl_page - (intptr_t)(X4B(pnat_base, PFPPL_SITE) + 5));
        pfppl_patched[0] = 0xe8;
        memcpy(pfppl_patched + 1, &rel, 4);
        pfppl_cell = 0;
        pfppl_changes = 0;
        if (pview_cas(PFPPL_SITE, pfppl_original, pfppl_patched, 5)) {
            pfppl_installed = 1;
        }
    } else if (!on && pfppl_installed) {
        pfppl_cell = 0;
        if (pview_cas(PFPPL_SITE, pfppl_patched, pfppl_original, 5)) {
            pfppl_installed = 0; /* the page stays: a thread may be in it */
        }
    }
}
#include "players/on_foot/pilot_foot_people/look.h"
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/on_foot/pilot_foot_people/rust_check.h"
#endif
#else
#include "players/on_foot/pilot_foot_people/rust.h"
#endif
