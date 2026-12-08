/* Nav octree sites (diagnostic, off by default): who invalidated navigation octrees, per site and phase.
 * Counts each call of X4's octree invalidation by phase (menu, load, run), site, caller, object class and
 * thread, so a count that differs between PCs names its source. It counts in nav_octree's stubs; no patch.
 * Turn on: native_gate_nav_octree_sites; needs native_gate_nav_octree 'deadline' or 'agreed' (the default).
 * Limits: 512 table entries, the rest counted as overflow; menu rows differ by design, the others must not.
 * History: docs/native/history/nav_octree_sites.md */

/* Entry points (callers in core/gate.c unless named).
 *   nos_arm(stubs)                  gate.nav_octree_sites: UI thread, before the load, after the stubs
 *   nos_note(site, ret, object)     nav_octree.h's invalidation and lookup stubs, any thread
 *   nos_restore()                   at the stop
 *   nos_row(index, out, cap)        gate.nav_octree_site_row: NAV_OCTREE_SITE rows, first tick and stop
 *   nos_status(out, cap)            gate.nav_octree_sites_status: NAV_OCTREE_SITES per tick
 * The gate.* methods are in determinism/navigation/lua/nav_octree_sites_lua.h. */

/* Switches: native_gate_nav_octree_sites (diagnostic, off by default; tools/dev/native_gate_defaults.lua).
 * Status: armed, active, entries, overflow, then per phase the totals of the invalidation sites. */

/* ---- Table ---- */

#define NOS_ENTRIES 512u
#define NOS_SITES 10u /* noct_site_of: 0..3 lookups, 4..7 the four call sites, 8 the tail jump, 9 other */
enum {
    NOS_MENU,
    NOS_LOAD,
    NOS_RUN,
    NOS_PHASES
};
typedef struct {
    uint64_t count, noid, last, first_tick, last_tick;
    uint32_t klass, ret;
    uint8_t phase, site, thread, used;
} nos_entry_t;
/* Under nos_lock, any thread. */
static nos_entry_t nos_entries[NOS_ENTRIES];
static uint64_t nos_totals[NOS_PHASES][NOS_SITES];
static unsigned nos_used;
static uint64_t nos_overflow;
static SRWLOCK nos_lock = SRWLOCK_INIT;
/* Counting is on (interlocked); armed (UI thread). */
static volatile LONG nos_active;
static int nos_armed;
/* The row texts of the phases and of the sites (X4's call sites by address, as the rows have them). */
static const char *const nos_phase_names[NOS_PHASES] = {"menu", "load", "run"};
static const char *const nos_site_names[NOS_SITES] = {"446a8b", "53f129", "53fcfa", "75b0db", "7450d3",
                                                      "745255", "753510", "784691", "tail",   "other"};

/* ---- Counting ---- */

/* Any thread, before the native invalidation: one call of the given site (return address ret) for object. */
static void nos_note(unsigned site, const void *ret, const void *object) {
    if (!InterlockedCompareExchange(&nos_active, 0, 0)) {
        return;
    }
    DWORD error = GetLastError();
    uint64_t id = 0, tick = stats.issued;
    uintptr_t vtable = 0;
    if (object) {
        read_local((const unsigned char *)object + 8, &id, 8);
        read_local(object, &vtable, 8);
    }
    uint32_t klass = vtable >= (uintptr_t)image && X4R(vtable) < X4_RVA_IMAGE_END ? (uint32_t)(X4R(vtable))
                                                                                  : 0xffffffffu;
    uint32_t from = (uintptr_t)ret >= (uintptr_t)image && X4R((uintptr_t)ret) < X4_RVA_IMAGE_END
                            ? (uint32_t)(X4R((uintptr_t)ret))
                            : 0xffffffffu;
    uint8_t phase = tick && boot_phase == 3       ? NOS_RUN
                    : boot_mode && boot_phase < 2 ? NOS_MENU
                                                  : NOS_LOAD,
            thread = (uint8_t)path_thread_class();
    if (site >= NOS_SITES) {
        site = NOS_SITES - 1;
    }
    unsigned h = (unsigned)(lockstep_mix(((uint64_t)klass << 32) ^ ((uint64_t)from << 8) ^
                                         ((uint64_t)site << 4) ^ ((uint64_t)thread << 1) ^ phase) &
                            (NOS_ENTRIES - 1));
    AcquireSRWLockExclusive(&nos_lock);
    ++nos_totals[phase][site];
    nos_entry_t *e = NULL;
    for (unsigned n = 0; n < NOS_ENTRIES; n++, h = (h + 1) & (NOS_ENTRIES - 1)) {
        nos_entry_t *c = &nos_entries[h];
        if (c->used && c->klass == klass && c->ret == from && c->site == site && c->thread == thread &&
            c->phase == phase) {
            e = c;
            break;
        }
        if (!c->used) {
            *c = (nos_entry_t){0, 0, 0, tick, tick, klass, from, phase, (uint8_t)site, thread, 1};
            ++nos_used;
            e = c;
            break;
        }
    }
    if (e) {
        ++e->count;
        if (!id) {
            ++e->noid;
        } else {
            e->last = id;
        }
        e->last_tick = tick;
    } else {
        ++nos_overflow;
    }
    ReleaseSRWLockExclusive(&nos_lock);
    SetLastError(error);
}

/* ---- Arm and restore ---- */

/* Before the load, on the MoveWorker, after the nav octree module installed its invalidation stubs. */
static int nos_arm(int stubs) {
    if (nos_armed) {
        return stats.active != 0;
    }
    if (!stubs || !stats.active || (boot_mode && boot_phase) || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    AcquireSRWLockExclusive(&nos_lock);
    memset(nos_entries, 0, sizeof(nos_entries));
    memset(nos_totals, 0, sizeof(nos_totals));
    nos_used = 0;
    nos_overflow = 0;
    ReleaseSRWLockExclusive(&nos_lock);
    nos_armed = 1;
    InterlockedExchange(&nos_active, 1);
    return 1;
}
static void nos_restore(void) {
    InterlockedExchange(&nos_active, 0);
}

/* ---- Rows ---- */

/* Table slot index (0..511): the entry, or "index=N free" for an unused slot; 0 past the table. */
static int nos_row(uint64_t index, char *out, size_t cap) {
    if (index >= NOS_ENTRIES) {
        return 0;
    }
    AcquireSRWLockShared(&nos_lock);
    nos_entry_t e = nos_entries[index];
    ReleaseSRWLockShared(&nos_lock);
    status_row row = status_begin(out, cap);
    if (!e.used) {
        status_u64(&row, "index", index);
        status_word(&row, "free");
    } else {
        unsigned klass = WORLD_KEY_NONE;
        uint64_t key = e.last ? world_identity_key(e.last, &klass) : 0;
        status_u64(&row, "index", index);
        status_text(&row, "phase", nos_phase_names[e.phase < NOS_PHASES ? e.phase : NOS_LOAD]);
        status_text(&row, "site", nos_site_names[e.site < NOS_SITES ? e.site : NOS_SITES - 1]);
        status_hex(&row, "from", e.ret);
        status_hex_digits(&row, "class", e.klass, 8);
        status_text(&row, "thread", path_thread_name(e.thread));
        status_u64(&row, "count", e.count);
        status_u64(&row, "noid", e.noid);
        status_key(&row, "last");
        status_append_char(&row, key ? (klass == WORLD_KEY_CREATED ? 'c' : 's') : '-');
        status_append_text(&row, ":");
        status_append_hex64(&row, key);
        status_hex64(&row, "runtime", e.last);
        status_u64(&row, "first", e.first_tick);
        status_u64(&row, "last_tick", e.last_tick);
    }
    return status_end(&row);
}
static int nos_status(char *out, size_t cap) {
    uint64_t totals[NOS_PHASES][NOS_SITES];
    unsigned used;
    uint64_t overflow;
    AcquireSRWLockShared(&nos_lock);
    memcpy(totals, nos_totals, sizeof(totals));
    used = nos_used;
    overflow = nos_overflow;
    ReleaseSRWLockShared(&nos_lock);
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", nos_armed);
    status_int(&row, "active", nos_active);
    status_uint(&row, "entries", used);
    status_u64(&row, "overflow", overflow);
    for (unsigned p = 0; p < NOS_PHASES && status_fits(&row); p++) {
        status_key(&row, nos_phase_names[p]);
        for (unsigned s = 4; s < NOS_SITES && status_fits(&row); s++) {
            status_append_text(&row, s == 4 ? "" : ",");
            status_append_text(&row, nos_site_names[s]);
            status_append_text(&row, ":");
            status_append_u64(&row, totals[p][s]);
        }
    }
    return status_end(&row);
}
