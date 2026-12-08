/* Join world part: the join watch's state, WATCHPCF rows, WATCHRULE and WATCHAIM (diagnostic). Included by
 * session/join/join_world.h only. */

/* ---- The join watch (diagnostic) ---- */

/* native_gate_join_watch (diagnostic, off): up to 8 objects by portable ID, one JOIN_WATCH row per object and
 * ancestor up to the sector at the saver's capture (side s), the joiner's admission after GRAVD (j) and after
 * the steps T+1 and T+2 on every side (t, u): what the radar's gather reads per level, both views' cached
 * parents, children and flags, and the object's radar unit. Read only, apart from X4's const predicates. */
#define JOIN_WATCH_MAX 8u
#define JOIN_WATCH_LEVELS 7u
#define JOIN_WATCH_PARENT 0x70u
#define JOIN_WATCH_FLAGS 0x1e4u
/* JOIN_WATCHRAW: the object's first bytes (a medium ship is larger than 0x800) */
#define JOIN_WATCH_RAW 0x1400u
#define JOIN_WATCH_REQ 0x318u /* and what this pointer of it points at (a weapon's fire request) */
#define JOIN_WATCH_RAW_REQ 0x100u
#define JOIN_WATCH_MOV 0x200u /* and the movement controller (Positional +0x200) */
#define JOIN_WATCH_RAW_MOV 0x200u
/* and a navigation or pilot controller's Agent (determinism/navigation/travel_snapshot.h) */
#define JOIN_WATCH_RAW_AGENT 0xf90u
/* and its command and probe block */
#define JOIN_WATCH_RAW_CMD 0x400u
/* and a steering model's active behaviour */
#define JOIN_WATCH_RAW_BEH 0x100u
/* The watched objects: set by gate.join_watch, resolved and dumped on the main thread; the hooks below append
 * their rows from any thread through Interlocked indices. */
static struct {
    uint64_t portable[JOIN_WATCH_MAX], runtime[JOIN_WATCH_MAX];
    unsigned n;
    uint64_t tick;
    int armed;
    unsigned char *volatile object[JOIN_WATCH_MAX];
} join_watch;

/* ---- WATCHPCF, WATCHRULE, WATCHAIM (diagnostic) ---- */

/* JOIN_WATCHPCF (with the watch): every PropagateCacheFlags call on a watched object whose flags hold the
 * transform bit, from its five call sites through the shared thunk slot (session/join/join.h): the step, the
 * call site, the flags and the view index, written with that step's JOIN_WATCH rows. */
#define JOIN_PCF_FN 0x3d46b0u
#define JOIN_PCF_ROWS 2048u
typedef struct {
    uint64_t tick;
    uint32_t site, flags, view, watched;
} join_pcf_row;
static join_pcf_row join_pcf_rows[JOIN_PCF_ROWS];
static volatile LONG join_pcf_n;
/* JOIN_WATCHRULE (with the watch): every line-of-fire ruling of the basic shoot controllers (1 clear, 2
 * blocked, 0 a second ray), logged through their vtable slot (an 8-byte CAS, put back at the gate's stop) and
 * written with the next dump: the hit, the target and the shooter as keys, the flag and the result. */
#define JOIN_RULE_SLOT 0x2b7fda8u /* the vtable's line-of-fire slot */
#define JOIN_RULE_FN 0x7e6cb0u
#define JOIN_RULE_ROWS 1024u
typedef struct {
    uint64_t tick;
    void *hit, *target, *shooter;
    uint32_t flag, result;
} join_rule_row;
static join_rule_row join_rule_rows[JOIN_RULE_ROWS];
static volatile LONG join_rule_n;
static volatile LONG64 join_rule_calls, join_rule_dropped;
static int join_rule_installed;
static int join_rule_hook(void *ctl, void *hit, void *target, void *shooter, unsigned char flag) {
    const int r = ((int (*)(void *, void *, void *, void *, unsigned char))(void *)(X4P(JOIN_RULE_FN)))(
            ctl, hit, target, shooter, flag);
    InterlockedIncrement64(&join_rule_calls);
    const LONG k = InterlockedIncrement(&join_rule_n) - 1;
    if (k < (LONG)JOIN_RULE_ROWS) {
        join_rule_row *w = &join_rule_rows[k];
        w->tick = stats.issued;
        w->hit = hit;
        w->target = target;
        w->shooter = shooter;
        w->flag = flag;
        w->result = (uint32_t)r;
    } else {
        InterlockedIncrement64(&join_rule_dropped);
    }
    return r;
}
static int join_rule_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(JOIN_RULE_SLOT), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    const uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(JOIN_RULE_SLOT)),
                                                                   (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(JOIN_RULE_SLOT), 8, old, &ignored);
    return actual == expected;
}
/* JOIN_WATCHAIM (with the watch, as JOIN_WATCHRULE): every aim point of the basic shoot controllers: the
 * target and the weapon as keys, the origin and the aim point as float bits, the result. */
#define JOIN_AIM_SLOT 0x2b7fd68u /* the vtable's aim slot */
#define JOIN_AIM_FN 0x7e72b0u
#define JOIN_AIM_ROWS 1024u
/* Each row also takes the moment of the call: the calling thread and its clock, the pathing selectors, and
 * the weapon's ship's navigation controller then (its last refresh's time and selector, the cached pose's
 * first row). */
typedef struct {
    uint64_t tick;
    void *target, *weapon;
    uint32_t origin[3], aim[3], result, rot[12];
    uint32_t thread, sel, cursor, navok;
    uint64_t now, refresh;
    uint32_t cache[4];
    uint32_t sel2, flags;
} join_aim_row; /* rot: the weapon frame's rows (origin+0x10..+0x3f) */
static join_aim_row join_aim_rows[JOIN_AIM_ROWS];
static volatile LONG join_aim_n;
static volatile LONG64 join_aim_dropped;
static int join_aim_installed;
typedef unsigned char (*join_aim_fn)(void *, float *, float *, void *, void *, const float *, float, float,
                                     unsigned char, unsigned char, unsigned char, unsigned char,
                                     unsigned char);
/* Before the original call: what the origin was just computed from. */
static void join_aim_moment(join_aim_row *w, void *weapon) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    unsigned char *ship = NULL, *nav = NULL;
    uintptr_t vt = 0;
    w->thread = GetCurrentThreadId();
    w->now = 0;
    w->refresh = 0;
    w->cursor = 0;
    w->navok = 0;
    memset(w->cache, 0, sizeof(w->cache));
    w->flags = 0;
    if (tls && tls[0]) {
        (void)join_read((unsigned char *)tls[0] + 0x300, &w->now, 8);
    }
    if (!join_read(X4P(0x38f4ee4u), &w->sel, 4)) {
        w->sel = ~0u;
    }
    if (!join_read(X4P(0x2f4b6f4u), &w->sel2, 4)) {
        w->sel2 = ~0u; /* g_PathingStateBufferIndex2: the written bank */
    }
    if (weapon && join_read((unsigned char *)weapon + 0x70, &ship, 8) && ship &&
        join_read(ship + JOIN_CONTROLLER, &nav, 8) && nav && join_read(nav, &vt, 8) &&
        vt == (uintptr_t)X4P(JOIN_NAV_VTABLE)) {
        w->navok = join_read(nav + 0xc0, &w->refresh, 8) && join_read(nav + 0xc8, &w->cursor, 4) &&
                   join_read(nav + 0x60, w->cache, 16);
        /* the transform getter's valid-cache test: bit 0 the written bank's flag, bit 1 the read bank's, bit
         * 2 whether the two blocks are one, bit 3 the block was read */
        unsigned char *pa = NULL, *pb = NULL, fw = 0, fr = 0;
        if (join_read(nav + 0x30, &pa, 8) && join_read(nav + 0x40, &pb, 8) && pb && w->sel2 < 2u &&
            w->sel < 2u && join_read(pb + (size_t)w->sel2 * 0x1a0u + 0x190u, &fw, 1) &&
            join_read(pb + (size_t)w->sel * 0x1a0u + 0x190u, &fr, 1)) {
            w->flags = (fw != 0) | ((fr != 0) << 1) | ((pa == pb) << 2) | 8u;
        }
    }
}
static unsigned char join_aim_hook(void *ctl, float *aim, float *second, void *target, void *weapon,
                                   const float *origin, float a, float b, unsigned char c, unsigned char d,
                                   unsigned char e, unsigned char f, unsigned char g) {
    join_aim_row moment;
    join_aim_moment(&moment, weapon);
    const unsigned char r = ((join_aim_fn)(void *)(X4P(JOIN_AIM_FN)))(ctl, aim, second, target, weapon,
                                                                      origin, a, b, c, d, e, f, g);
    const LONG k = InterlockedIncrement(&join_aim_n) - 1;
    if (k < (LONG)JOIN_AIM_ROWS) {
        join_aim_row *w = &join_aim_rows[k];
        w->thread = moment.thread;
        w->sel = moment.sel;
        w->cursor = moment.cursor;
        w->navok = moment.navok;
        w->now = moment.now;
        w->refresh = moment.refresh;
        memcpy(w->cache, moment.cache, sizeof(w->cache));
        w->sel2 = moment.sel2;
        w->flags = moment.flags;
        w->tick = stats.issued;
        w->target = target;
        w->weapon = weapon;
        w->result = r;
        if (!origin || !join_read(origin, w->origin, 12)) {
            memset(w->origin, 0, 12);
        }
        if (!origin || !join_read((const unsigned char *)origin + 0x10, w->rot, sizeof(w->rot))) {
            memset(w->rot, 0, sizeof(w->rot));
        }
        if (!aim || !join_read(aim, w->aim, 12)) {
            memset(w->aim, 0, 12);
        }
    } else {
        InterlockedIncrement64(&join_aim_dropped);
    }
    return r;
}
static int join_aim_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(JOIN_AIM_SLOT), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    const uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(JOIN_AIM_SLOT)),
                                                                   (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(JOIN_AIM_SLOT), 8, old, &ignored);
    return actual == expected;
}
static void join_rule_install(void) {
    if (!join_aim_installed &&
        join_aim_swap((uint64_t)(uintptr_t)(X4P(JOIN_AIM_FN)), (uint64_t)(uintptr_t)join_aim_hook)) {
        join_aim_installed = 1;
    }
    if (!join_rule_installed &&
        join_rule_swap((uint64_t)(uintptr_t)(X4P(JOIN_RULE_FN)), (uint64_t)(uintptr_t)join_rule_hook)) {
        join_rule_installed = 1;
    }
}
static void join_rule_restore(void) {
    if (join_aim_installed &&
        join_aim_swap((uint64_t)(uintptr_t)join_aim_hook, (uint64_t)(uintptr_t)(X4P(JOIN_AIM_FN)))) {
        join_aim_installed = 0;
    }
    if (join_rule_installed &&
        join_rule_swap((uint64_t)(uintptr_t)join_rule_hook, (uint64_t)(uintptr_t)(X4P(JOIN_RULE_FN)))) {
        join_rule_installed = 0;
    }
}
