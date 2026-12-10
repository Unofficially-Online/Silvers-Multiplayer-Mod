/* Gate sweep: a ship that passes a gate or an accelerator between two steps is taken through it.
 * X4 takes a ship through when its body touches the gate's thin trigger disc in a physics step; a lockstep
 * session steps physics 30 times a second, so a ship in travel mode flew through untouched. After each gate's
 * update the players' ships are measured in the gate's frame; a crossing X4's trigger did not take is handed
 * to X4's own trigger three ticks later, the same on every PC.
 * On in every session: native_gate_gate_sweep (off in a session with the Linux gate: no twin). Stop: 229.
 * History: docs/native/history/gate_sweep.md */

#ifndef X4MP_RUST_GATE_SWEEP /* the C module; Rust: src/native/rust/engine */

/* Entry points (callers in core/gate.c).
 *   gsw_arm()                     gate.gate_sweep: UI thread, before the snapshot load and the first frame
 *   gsw_update(gate)              called by X4 through Gate slot 674 (the gate's frame update)
 *   gsw_trigger(gate, object)     called by X4 through Gate slot 1068 (an object touched the trigger)
 *   gsw_tick()                    the gate tick, frame thread: hands over the crossings X4 did not take
 *   gsw_check()                   every gate tick: both entries still ours, else stop 229
 *   gsw_uninstall()               at the stop
 *   gsw_status(out, capacity)     gate.gate_sweep_status: the GATE_SWEEP row
 * The gate.* methods are in determinism/navigation/lua/gate_sweep_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_gate_sweep   on; needs native_gate_view_points
 * Stop reason 229 (GSW_STOP_REASON): an entry was lost (check=entry_lost).
 * Status GATE_SWEEP: installed, updates (sweeps), crossings (noted), taken (X4's own trigger), fired (handed
 * to X4), left (the ship had left the sector, or the note was too old), why. */

/* ---- X4 facts ---- */

#include "determinism/navigation/gate_sweep/types.h"

/* ---- Constants and state ---- */

static gsw_entry gsw_entries[GSW_ENTRIES];
/* The entries are under gsw_lock, any thread. */
static CRITICAL_SECTION gsw_lock;
static volatile LONG gsw_lock_ready;
/* Set on the UI thread at arm and stop; interlocked counters. */
static int gsw_armed, gsw_installed;
static const char *gsw_why = "-", *gsw_check_why = "-";
static volatile LONG64 gsw_updates, gsw_crossings, gsw_taken, gsw_fired, gsw_left;
/* X4's functions (gsw_pins), or a test's. */
static gsw_fns gsw_fn;

/* ---- X4's functions ---- */

static void gsw_lock_on(void) {
    if (InterlockedCompareExchange(&gsw_lock_ready, 1, 0) == 0) {
        InitializeCriticalSection(&gsw_lock), InterlockedExchange(&gsw_lock_ready, 2);
    }
    while (InterlockedCompareExchange(&gsw_lock_ready, 2, 2) != 2) {
        YieldProcessor();
    }
    EnterCriticalSection(&gsw_lock);
}
static void gsw_lock_off(void) {
    LeaveCriticalSection(&gsw_lock);
}
#include "determinism/navigation/gate_sweep/c_kept_fns.h"
/* The sector ancestor (class 0x58). */
static void *gsw_sector_of(void *component) {
    unsigned char *a = (unsigned char *)component;
    for (unsigned depth = 0; a && depth < 24; depth++) {
        if (gsw_fn.is_class(a, 0x58)) {
            return a;
        }
        if (!read_local(a + 0x70, &a, 8)) {
            return NULL;
        }
    }
    return NULL;
}
#include "determinism/navigation/gate_sweep/c_kept_pins.h"

/* ---- The sweep ---- */

static gsw_entry *gsw_find(uint64_t gate_id, uint64_t ship_id, uint64_t tick, int make) {
    gsw_entry *free_one = NULL, *oldest = NULL;
    for (unsigned i = 0; i < GSW_ENTRIES; i++) {
        gsw_entry *e = &gsw_entries[i];
        if (e->used && e->gate_id == gate_id && e->ship_id == ship_id) {
            return e;
        }
        if (!e->used) {
            if (!free_one) {
                free_one = e;
            }
        } else if (!e->pending && (!oldest || e->tick < oldest->tick)) {
            oldest = e;
        }
    }
    if (!make) {
        return NULL;
    }
    gsw_entry *e = free_one ? free_one : oldest;
    if (!e) {
        return NULL;
    }
    memset(e, 0, sizeof(*e));
    e->used = 1;
    e->gate_id = gate_id;
    e->ship_id = ship_id;
    e->tick = tick;
    return e;
}
/* After X4's update of a gate: measure every view point's ship in the gate's frame and
 * note a crossing no step touched. */
static void gsw_sweep(void *gate) {
    float radius = 0, half = 0;
    uint64_t gate_id = 0;
    if (!gate || !gsw_fn.disc(gate, &radius, &half) || !read_local((unsigned char *)gate + 8, &gate_id, 8)) {
        return;
    }
    if (view_mode != VIEW_PLAYERS || !InterlockedCompareExchange(&view_active, 0, 0)) {
        return;
    }
    double *now = gsw_fn.now();
    if (!now) {
        return;
    }
    const uint64_t tick = gsw_fn.tick();
    const unsigned count = view_count < VIEW_MAX ? view_count : VIEW_MAX;
    InterlockedIncrement64(&gsw_updates);
    for (unsigned i = 0; i < count; i++) {
        unsigned char *const ship = (unsigned char *)x4_component_pointer(view_points[i]);
        uint64_t id = 0;
        if (!ship || !read_local(ship + 8, &id, 8) || id != view_ids[i] || !gsw_fn.is_class(ship, 0x49)) {
            continue;
        }
        float m[16] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        gsw_fn.gtr(ship, m, *now, gate, 0);
        const float x = m[0], y = m[1], z = m[2];
        if (!(fabsf(x) < GSW_NEAR && fabsf(y) < GSW_NEAR && fabsf(z) < GSW_NEAR)) {
            continue;
        }
        const int cur = z > half ? 1 : z < -half ? -1 : 0;
        gsw_lock_on();
        gsw_entry *e = gsw_find(gate_id, id, tick, 1);
        if (e) {
            if (!e->tick || tick <= e->tick || tick - e->tick > GSW_GAP) {
                e->side = 0;
                e->touched = 0;
            }
            if (cur) {
                if (e->side && cur != e->side && !e->pending) {
                    const float t = e->z / (e->z - z), cx = e->x + t * (x - e->x), cy = e->y + t * (y - e->y);
                    if (cx * cx + cy * cy <= radius * radius) {
                        e->pending = 1;
                        e->taken = e->touched;
                        e->noted = tick;
                        e->gate = gate;
                        e->ship = ship;
                        InterlockedIncrement64(&gsw_crossings);
                        if (e->taken) {
                            InterlockedIncrement64(&gsw_taken);
                        }
                    }
                }
                e->side = (signed char)cur;
                e->x = x;
                e->y = y;
                e->z = z;
                e->touched = 0;
            }
            e->tick = tick;
        }
        gsw_lock_off();
    }
}

/* ---- X4's two entries ---- */

/* Gate slot 674: X4's update, then the sweep. */
static void gsw_update(void *gate) {
    gsw_fn.update(gate);
    if (gsw_installed) {
        gsw_sweep(gate);
    }
}
/* Gate slot 1068: X4's trigger, then a noted crossing of a view point's ship (or a
 * ship that carries it) is X4's own. */
static void gsw_trigger(void *gate, void *object) {
    gsw_fn.trigger(gate, object);
    uint64_t gate_id = 0;
    if (!gsw_installed || !gate || !object || !read_local((unsigned char *)gate + 8, &gate_id, 8)) {
        return;
    }
    gsw_lock_on();
    for (unsigned i = 0; i < GSW_ENTRIES; i++) {
        gsw_entry *e = &gsw_entries[i];
        if (!e->used || e->gate_id != gate_id) {
            continue;
        }
        unsigned char *a = (unsigned char *)object;
        for (unsigned depth = 0; a && depth < 8; depth++) {
            uint64_t id = 0;
            if (read_local(a + 8, &id, 8) && id == e->ship_id) {
                if (e->pending && !e->taken) {
                    InterlockedIncrement64(&gsw_taken);
                    e->taken = 1;
                }
                e->touched = 1;
                break;
            }
            if (!read_local(a + 0x70, &a, 8)) {
                break;
            }
        }
    }
    gsw_lock_off();
}

/* ---- The hand-over at the gate tick ---- */

/* The gate tick (frame thread, before the frame): hand each crossing X4 did not take to X4's trigger, in the
 * order of gate and ship ID, GSW_DELAY ticks after it was noted. */
static void gsw_tick(void) {
    if (!gsw_installed) {
        return;
    }
    const uint64_t tick = gsw_fn.tick();
    for (;;) {
        gsw_entry *next = NULL;
        gsw_lock_on();
        for (unsigned i = 0; i < GSW_ENTRIES; i++) {
            gsw_entry *e = &gsw_entries[i];
            if (!e->used || !e->pending || tick < e->noted + GSW_DELAY) {
                continue;
            }
            if (!next || e->gate_id < next->gate_id ||
                (e->gate_id == next->gate_id && e->ship_id < next->ship_id)) {
                next = e;
            }
        }
        void *gate = NULL, *ship = NULL;
        uint64_t ship_id = 0, gate_id = 0;
        int taken = 0, stale = 0;
        if (next) {
            gate = next->gate;
            ship = next->ship;
            ship_id = next->ship_id;
            gate_id = next->gate_id;
            taken = next->taken;
            stale = tick > next->noted + GSW_DELAY + GSW_GAP;
            next->pending = 0;
            next->taken = 0;
        }
        gsw_lock_off();
        if (!next) {
            break;
        }
        uint64_t now_ship = 0, now_gate = 0;
        if (taken) {
            continue;
        }
        if (stale || !read_local((unsigned char *)ship + 8, &now_ship, 8) || now_ship != ship_id ||
            !read_local((unsigned char *)gate + 8, &now_gate, 8) || now_gate != gate_id ||
            gsw_sector_of(ship) != gsw_sector_of(gate)) {
            InterlockedIncrement64(&gsw_left);
            continue;
        }
        InterlockedIncrement64(&gsw_fired);
        gsw_fn.trigger(gate, ship);
    }
}

/* ---- Install, check, restore ---- */

#include "determinism/navigation/gate_sweep/c_kept.h"
/* gate.gate_sweep(): before the snapshot load and the first admitted frame, on the UI thread; 1 armed. */
static int gsw_arm(void) {
    if (gsw_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        gsw_why = "late";
        return 0;
    }
    if (!gsw_pins()) {
        gsw_why = "pins";
        return 0;
    }
    if (!gsw_install()) {
        return 0;
    }
    gsw_armed = 1;
    return 1;
}

/* ---- Status ---- */

static int gsw_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", gsw_installed);
    status_i64(&row, "updates", gsw_updates);
    status_i64(&row, "crossings", gsw_crossings);
    status_i64(&row, "taken", gsw_taken);
    status_i64(&row, "fired", gsw_fired);
    status_i64(&row, "left", gsw_left);
    status_text(&row, "why", gsw_why);
    status_text(&row, "check", gsw_check_why);
    return status_end(&row);
}
#else
#include "determinism/navigation/gate_sweep/rust.h"
#endif
