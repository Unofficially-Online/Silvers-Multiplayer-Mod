/* A seated player can have a parent without being listed among that room's children.
 * Recompute in the player's scope, then propagate to a lagging computer. Only retry when
 * a level falls below the last answer. Player one is a read-only reference. */
typedef unsigned char (*ppat_own_fn)(void *component);
static struct {
    int on;
    volatile LONG64 checks, runs, children, still, refused, notlive, faults;
    int got[PILOT_SLOTS + 1], cgot[PILOT_SLOTS + 1];
    unsigned seen_mask;
    int seen[PILOT_SLOTS + 1][5];
    int (*enter_override)(unsigned k), (*leave_override)(unsigned k);
    ppat_own_fn own_override;
} ppat;
#define ppat_on ppat.on
#define ppat_checks ppat.checks
#define ppat_runs ppat.runs
#define ppat_children ppat.children
#define ppat_still ppat.still
#define ppat_refused ppat.refused
#define ppat_notlive ppat.notlive
#define ppat_faults ppat.faults
#define ppat_got ppat.got
#define ppat_cgot ppat.cgot
#define ppat_seen_mask ppat.seen_mask
#define ppat_seen ppat.seen
#define ppat_enter_override ppat.enter_override
#define ppat_leave_override ppat.leave_override
#define ppat_own_override ppat.own_override

static int ppat_level(const unsigned char *component) {
    int32_t level = -1;
    if (!component || !x4_component_read_attention_at(component, &level, 4)) {
        return -1;
    }
    return level;
}
static unsigned char *ppat_parent(const unsigned char *component) {
    unsigned char *parent = NULL;
    if (!component || !x4_component_read_parent_at(component, &parent, 8)) {
        return NULL;
    }
    return parent;
}
/* The watch: the levels of a player, its parent, its computer and the context running on that computer. */
static void ppat_watch(unsigned k, unsigned char *player, unsigned char *parent, unsigned char *computer) {
    unsigned char *stack = NULL, *top = NULL;
    int32_t level = -1;
    uint32_t wake = 0;
    ppat_seen[k][0] = ppat_level(player);
    ppat_seen[k][1] = ppat_level(parent);
    ppat_seen[k][2] = ppat_level(computer);
    ppat_seen[k][3] = -1;
    ppat_seen[k][4] = -1;
    ppat_seen_mask |= 1u << k;
    if (computer && read_local(computer + PPAT_STACK, &stack, 8) && stack &&
        x4_ai_call_stack_context_read_owner_at(stack, &top, 8) && top &&
        read_local(top + PPAT_CONTEXT_LEVEL, &level, 4) &&
        x4_ai_script_context_read_wake_mask_at(top, &wake, 4)) {
        ppat_seen[k][3] = level;
        ppat_seen[k][4] = (int)wake;
    }
}
static unsigned char ppat_own(unsigned char *component) {
    if (ppat_own_override) {
        return ppat_own_override(component);
    }
    ppat_own_fn *vtable;
    memcpy(&vtable, component, sizeof(vtable));
    return vtable[PPAT_OWN / 8](component);
}
/* Slot k's player and computer to their levels, inside slot k's scope (the pass: no scope open). */
static void ppat_raise(unsigned k, pslot_slot *s, int parent_level) {
    prat_set_fn set = prat_setter();
    unsigned char live = 0;
    int fault = 0;
    if (!(ppat_enter_override ? ppat_enter_override(k) : pslot_enter(k))) {
        InterlockedIncrement64(&ppat_refused);
        return;
    }
    __try {
        if (x4_component_read_in_universe_at(s->player, &live, 1) && live) {
            set(s->player, 1);
        } else {
            /* A child outside the room's tree inherits the room level directly. */
            set(s->player, parent_level);
            InterlockedIncrement64(&ppat_notlive);
        }
        const int level = ppat_level(s->player);
        unsigned char *computer = pvehk_computer_of(s->player);
        const int below = ppat_level(computer);
        if (computer && level > 0 && below >= 0 && below < level) {
            unsigned char child_live = 0;
            const int compute = ppat_own(computer) &&
                                x4_component_read_in_universe_at(computer, &child_live, 1) && child_live;
            set(computer, compute ? 1 : level);
            InterlockedIncrement64(&ppat_children);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (!(ppat_leave_override ? ppat_leave_override(k) : pslot_leave(k))) {
        pnat_async_fail("player_attention_leave");
    }
    if (fault) {
        InterlockedIncrement64(&ppat_faults);
        pnat_async_fail("player_attention_fault");
        return;
    }
    InterlockedIncrement64(&ppat_runs);
    ppat_got[k] = ppat_level(s->player);
    {
        const int c = ppat_level(pvehk_computer_of(s->player));
        ppat_cgot[k] = c > 0 ? c : 0;
    }
    if (ppat_got[k] < parent_level) {
        InterlockedIncrement64(&ppat_still);
    }
}
static void ppat_pass(void) {
    if (!ppat_on) {
        return;
    }
    {
        unsigned char *const p1 = pslot_p1;   /* slot 1, the reference: read only */
        if (p1) {
            const LONG swapped = InterlockedCompareExchange(&pres_parent_swapped, 0, 0);
            ppat_watch(1, p1, swapped ? pres_parent_saved : ppat_parent(p1), pvehk_computer_of(p1));
        }
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        pslot_slot *s = &pslots[k];
        if (!s->player) {
            continue;
        }
        unsigned char *const parent = ppat_parent(s->player);
        unsigned char *const computer = pvehk_computer_of(s->player);
        ppat_watch(k, s->player, parent, computer);
        if (!s->seated || !pilot_slot_someone(k, stats.issued) || !parent) {
            continue;
        }
        InterlockedIncrement64(&ppat_checks);
        const int level = ppat_seen[k][0], parent_level = ppat_seen[k][1], below = ppat_seen[k][2];
        if (level < 0 || parent_level < 0) {
            continue;
        }
        const int low = level < parent_level && (!ppat_got[k] || level < ppat_got[k]);
        const int child = computer && below >= 0 && below < level && level > 0 &&
                          (!ppat_cgot[k] || below < ppat_cgot[k]);
        if (low || child) {
            ppat_raise(k, s, parent_level);
            ppat_watch(k, s->player, parent, computer);
        }
    }
}
static void ppat_reset(void) {
    ppat_checks = ppat_runs = ppat_children = ppat_still = ppat_refused = ppat_notlive = ppat_faults = 0;
    memset(ppat_got, 0, sizeof(ppat_got));
    memset(ppat_cgot, 0, sizeof(ppat_cgot));
    ppat_seen_mask = 0;
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        for (unsigned i = 0; i < 5; i++) {
            ppat_seen[k][i] = -1;
        }
    }
}
/* Append the readings, returning zero on overflow and the old length while disabled. */
static int ppat_status(char *out, size_t capacity, int n) {
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    if (!ppat_on) {
        return n;
    }
    int more = snprintf(out + n, capacity - (size_t)n, " pat=%d:%lld/%lld/%lld/%lld/%lld/%lld/%lld", ppat_on,
                        (long long)ppat_checks, (long long)ppat_runs, (long long)ppat_children,
                        (long long)ppat_still, (long long)ppat_refused, (long long)ppat_notlive,
                        (long long)ppat_faults);
    if (more < 0 || (size_t)(n + more) >= capacity) {
        return 0;
    }
    n += more;
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        if (!(ppat_seen_mask >> k & 1u)) {
            continue;
        }
        more = snprintf(out + n, capacity - (size_t)n, " pat%u=%d/%d/%d/%d/%x", k, ppat_seen[k][0],
                        ppat_seen[k][1], ppat_seen[k][2], ppat_seen[k][3], (unsigned)ppat_seen[k][4]);
        if (more < 0 || (size_t)(n + more) >= capacity) {
            return 0;
        }
        n += more;
    }
    return n;
}
