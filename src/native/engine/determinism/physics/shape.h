/* Shape: a fixture body's shape refresh draws from a keyed word, and its first refresh is aligned.
 * X4's per-body shape update draws its next randomized deadline from the thread's random word. The gate
 * takes its entry and runs X4's update on a seed of (tick, actor, record, call), then puts the word back.
 * A holder seen for the first time is made due now, so the first refresh is the same on every client.
 * On in every session: native_gate_shape_rng, native_gate_shape_initial_refresh.
 * Limits: fixture ships and the two docks of the docking fixture. History: docs/native/history/shape.md */

/* Entry points.
 *   shape_install(seed, initial, docking, full)  core/gate.c at boot (boot option bits 20..22; 44, 45 add the
 *                                                docks), else stop 46
 *   shape_move(record, flag)                     called by X4 through thunk slot 384; keyed on the UI thread
 *   shape_bind_dock(slot, anchor, object)        Lua gate.register_dock_collider: the docking fixture's docks
 *   shape_restore()                              at the stop
 * Read by others: shape_installed, shape_seeded, shape_failures (stop 46), shape_lifetimes and
 * shape_lifetime_count (SHAPE_LIFETIME rows), shape_samples (SHAPE rows).
 * The Lua methods are in determinism/physics/lua/shape_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_shape_rng               default on (boot option bit 21): the draws are keyed
 *   native_gate_shape_initial_refresh   default on (bit 22): a new holder is due now
 *   native_gate_shape_diag              diagnostic, off by default (bit 20): SHAPE rows
 *   native_gate_shape_lifetimes         diagnostic: SHAPE_LIFETIME rows
 *   native_gate_docking_shape_rng, _refresh   the two-player docking fixture (bits 44, 45)
 * Stop: 46 the hook could not be installed, or a fixture's update could not be keyed. */

/* ---- The site, records and state ---- */

#define SHAPE_ENTRY 0xbff80u
#define SHAPE_EXTRA_ROLES 15u /* Three known scenes, five native object layers. */
#define SHAPE_RECORDS (2u + SHAPE_EXTRA_ROLES)
typedef void (*shape_fn)(void *, unsigned char);
typedef struct {
    uint64_t tick, calls, total_calls, time, due_before, due_after, native_due_after, rng_before, rng_after,
            init_total, last_init;
    unsigned flag, initialized, forced;
} shape_sample;
static shape_sample shape_samples[ACTOR_CAPACITY][SHAPE_RECORDS];
typedef struct {
    void *holder;
    uint64_t id;
} shape_holder_key;
static shape_holder_key shape_initialized[ACTOR_CAPACITY][SHAPE_RECORDS];
typedef struct {
    void *record;
    uint32_t body_id;
    unsigned replaced;
} shape_extra_identity;
static shape_extra_identity shape_extra[2][SHAPE_EXTRA_ROLES];
static unsigned shape_extra_registered, shape_extra_replaced;
static unsigned char *shape_dock_objects[2], *shape_dock_anchors[2];
static uint64_t shape_dock_ids[2], shape_dock_anchor_ids[2];
static int shape_docking, shape_dock_full;
static unsigned shape_dock_registered;
static int shape_installed, shape_restored, shape_seeded, shape_initial;
static unsigned shape_inits;
static uint64_t shape_original_word, shape_patched_word, shape_calls, shape_failures;
static uint64_t shape_forced_refreshes;
#define SHAPE_LIFETIMES 256u
typedef struct {
    void *record, *holder;
    uint32_t body_id;
    unsigned present;
    uint64_t holder_id;
} shape_identity;
typedef struct {
    uint64_t tick, ordinal, due_before;
    unsigned actor, which, seen, initialized;
    shape_identity before, after;
} shape_lifetime;
static shape_identity shape_identities[ACTOR_CAPACITY][SHAPE_RECORDS];
static shape_lifetime shape_lifetimes[SHAPE_LIFETIMES];
static unsigned shape_lifetime_count;
static uint64_t shape_lifetime_dropped;
static uint64_t shape_lifetime_calls;

/* ---- The docks' bodies ---- */

/* Slot state of a BodyID in a Jolt body manager (index in the low 23 bits, generation above):
 * 1 = the slot holds exactly this body, 0 = the body is gone (a free slot or a later generation),
 * -1 = unreadable or out of range. */
static int shape_body_slot(unsigned char *manager, uint32_t body_id) {
    uint64_t count;
    unsigned char *bodies, *body;
    uint32_t actual;
    if (!read_local(manager, &count, 8) || count > 0x800000u || (body_id & 0x7fffffu) >= count ||
        !read_local(manager + 0x10, &bodies, 8) || !bodies ||
        !read_local(bodies + (body_id & 0x7fffffu) * 8, &body, 8)) {
        return -1;
    }
    if (!body || ((uintptr_t)body & 1)) {
        return 0;
    }
    if (!read_local(body + 0x70, &actual, 4)) {
        return -1;
    }
    return actual == body_id;
}
/* A dock's other records are not in the component's two body slots: their role (scene x layer) is resolved
 * from the live Jolt body and must be unique. A role is re-registered only when its old body is provably gone
 * from the scene's body manager; the role keys the stream, so the seeds stay. Anything else fails closed.
 * Never seeded from an address or a process-local BodyID. */
static int shape_extra_role(unsigned dock, unsigned char *record, unsigned *which) {
    static const unsigned scene_rvas[3] = {X4_RVA_PHYSICS_SCENE_MAIN, X4_RVA_PHYSICS_SCENE_CUTSCENE,
                                           0x38f0738u};
    unsigned char *object, *xbody, *scene, *system, *iface, *manager, *bodies, *body;
    void *userdata, *known;
    uint64_t count, id;
    uint32_t body_id, actual_id;
    uint16_t layer;
    unsigned scene_role = 3;
    if (dock >= 2 || !record || !read_local(record, &object, 8) || object != shape_dock_objects[dock] ||
        !read_local(object + 8, &id, 8) || id != shape_dock_ids[dock] ||
        !read_local(record + 0x10, &xbody, 8) || !xbody || !read_local(xbody + 8, &body_id, 4) ||
        body_id == 0xffffffffu || !read_local(record + 0x18, &scene, 8) || !scene) {
        return 0;
    }
    for (unsigned i = 0; i < 3; i++) {
        if (read_local(X4P(scene_rvas[i]), &known, 8) && scene == known) {
            if (scene_role != 3) {
                return 0;
            }
            scene_role = i;
        }
    }
    if (scene_role == 3 || !read_local(scene + 0x20, &system, 8) || !system ||
        !read_local(system + 0x1b8, &iface, 8) || !iface || !read_local(iface + 8, &manager, 8) || !manager ||
        !read_local(manager, &count, 8) || count > 0x800000u || (body_id & 0x7fffffu) >= count ||
        !read_local(manager + 0x10, &bodies, 8) || !bodies ||
        !read_local(bodies + (body_id & 0x7fffffu) * 8, &body, 8) || !body || ((uintptr_t)body & 1) ||
        !read_local(body + 0x70, &actual_id, 4) || actual_id != body_id ||
        !read_local(body + 0x50, &userdata, 8) || userdata != record || !read_local(body + 0x74, &layer, 2) ||
        layer >= 5) {
        return 0;
    }
    unsigned role = scene_role * 5 + layer;
    shape_extra_identity *entry = &shape_extra[dock][role];
    if (entry->record && (entry->record != record || entry->body_id != body_id)) {
        if (entry->body_id == body_id || shape_body_slot(manager, entry->body_id) != 0) {
            return 0;
        }
        entry->record = record;
        entry->body_id = body_id;
        ++entry->replaced;
        ++shape_extra_replaced;
    }
    if (!entry->record) {
        entry->record = record;
        entry->body_id = body_id;
        ++shape_extra_registered;
    }
    *which = 2 + role;
    return 1;
}

/* ---- Holder lifetimes ---- */

static int shape_holder_id(void *holder, uint64_t *id) {
    *id = 0;
    return !holder || (read_local((unsigned char *)holder + 8, id, 8) && *id != 0);
}
static int shape_holder_seen(unsigned actor, void *holder, uint64_t id) {
    for (unsigned i = 0; i < (actor_is_dock(actor) ? SHAPE_RECORDS : 2u); i++) {
        if (shape_initialized[actor - 1][i].holder == holder && shape_initialized[actor - 1][i].id == id) {
            return 1;
        }
    }
    return 0;
}
static shape_lifetime *shape_lifetime_observe(unsigned actor, unsigned which, void *record, void *holder) {
    void *xbody;
    uint32_t body_id = UINT32_MAX;
    uint64_t holder_id;
    if (gate_play_mode) {
        return NULL;
    }
    if (!read_local((unsigned char *)record + 0x10, &xbody, 8) ||
        (xbody && !read_local((unsigned char *)xbody + 8, &body_id, 4)) ||
        !shape_holder_id(holder, &holder_id)) {
        ++shape_failures;
        return NULL;
    }
    shape_identity *old = &shape_identities[actor - 1][which];
    if (old->present && old->record == record && old->holder == holder && old->body_id == body_id &&
        old->holder_id == holder_id) {
        return NULL;
    }
    /* Drained only with native_gate_shape_lifetimes: rows, so a full table loses rows and keeps the
     * session. */
    if (shape_lifetime_count == SHAPE_LIFETIMES) {
        ++shape_lifetime_dropped;
        *old = (shape_identity){record, holder, body_id, 1, holder_id};
        return NULL;
    }
    shape_lifetime *e = &shape_lifetimes[shape_lifetime_count++];
    memset(e, 0, sizeof(*e));
    e->tick = stats.issued;
    e->ordinal = ++shape_lifetime_calls;
    e->actor = actor;
    e->which = which;
    e->before = *old;
    *old = (shape_identity){record, holder, body_id, 1, holder_id};
    e->after = *old;
    e->seen = holder && shape_holder_seen(actor, holder, holder_id);
    if (holder && !read_local((unsigned char *)holder + 0x28, &e->due_before, 8)) {
        ++shape_failures;
    }
    return e;
}
/* The docking fixture binds a DockArea under its anchor, once per slot. */
static int shape_bind_dock(unsigned slot, unsigned char *anchor, unsigned char *object) {
    void *type;
    uint64_t id, anchor_id;
    unsigned char *parent = object;
    if (slot < 1 || slot > 2 || !anchor || !object || anchor == object || !read_local(object, &type, 8) ||
        type != X4P(X4_RVA_DOCK_AREA_VTABLE) || !read_local(object + 8, &id, 8) || !id ||
        !read_local(anchor + 8, &anchor_id, 8) || !anchor_id) {
        return 0;
    }
    unsigned i = slot - 1;
    for (unsigned depth = 0; depth < 16 && parent != anchor; depth++) {
        if (!x4_component_read_parent_at(parent, &parent, 8) || !parent) {
            return 0;
        }
    }
    if (parent != anchor || shape_dock_objects[1 - i] == object || shape_dock_anchors[1 - i] == anchor) {
        return 0;
    }
    if (shape_dock_objects[i]) {
        return shape_dock_objects[i] == object && shape_dock_ids[i] == id &&
               shape_dock_anchors[i] == anchor && shape_dock_anchor_ids[i] == anchor_id;
    }
    shape_dock_objects[i] = object;
    shape_dock_ids[i] = id;
    shape_dock_anchors[i] = anchor;
    shape_dock_anchor_ids[i] = anchor_id;
    ++shape_dock_registered;
    return 1;
}

/* ---- The keyed update ---- */

/* X4's update with the keyed word, a new holder made due; the caller's word comes back even when it
 * unwinds. */
static void shape_execute(shape_fn original, shape_sample *s, unsigned actor, unsigned which, uint64_t *rng,
                          void *record, unsigned char *holder, double time, unsigned char flag) {
    uint64_t saved = rng ? *rng : 0;
    s->initialized = s->forced = 0;
    s->due_before = s->due_after = s->native_due_after = 0;
    if (holder) {
        uint64_t holder_id;
        if (!shape_holder_id(holder, &holder_id)) {
            ++shape_failures;
            original(record, flag);
            return;
        }
        memcpy(&s->due_before, holder + 0x28, 8);
        /* (holder, ID) tells a new holder from a recycled address; local bookkeeping, never hashed. */
        if (shape_initial && !shape_holder_seen(actor, holder, holder_id)) {
            *(double *)(holder + 0x28) = time - gate_step_dt();
            s->initialized = 1;
            ++shape_inits;
            ++s->init_total;
            s->last_init = stats.issued;
        }
        /* Every role is remembered: replacing another role of a shared holder does not make it new. */
        if (shape_initial) {
            shape_initialized[actor - 1][which] = (shape_holder_key){holder, holder_id};
        }
        /* X4's intervals also depend on view distance and bounds; the docks' full cadence drops them. */
        if (shape_dock_full && actor_is_dock(actor)) {
            *(double *)(holder + 0x28) = time - gate_step_dt();
            s->forced = 1;
            ++shape_forced_refreshes;
        }
    }
    const int restore_rng = shape_seeded && rng;
    __try {
        if (restore_rng) {
            *rng = actor_seed(0x53484150455f5550ULL, stats.issued, actor, which, s->calls, 0);
        }
        s->rng_before = rng ? *rng : 0;
        original(record, flag);
        s->rng_after = rng ? *rng : 0;
    } __finally {
        DWORD error = GetLastError();
        if (restore_rng) {
            *rng = saved;
        }
        if (AbnormalTermination()) {
            InterlockedIncrement64((volatile LONG64 *)&shape_failures);
        }
        SetLastError(error);
    }
    if (holder) {
        memcpy(&s->native_due_after, holder + 0x28, 8);
        if (s->forced) {
            *(double *)(holder + 0x28) = time;
        }
        memcpy(&s->due_after, holder + 0x28, 8);
    }
}
/* The detour's target: a fixture ship's or dock's record is keyed (docks are actors 13 and 14). */
static void shape_move(void *record, unsigned char flag) {
    registry_observe_owner(record, 0, REGISTRY_SHAPE);
    shape_fn original = (shape_fn)(thunk + 384);
    unsigned actor = 0, which = 0;
    unsigned char *object, *holder;
    if (stats.active && boot_phase == 3 && GetCurrentThreadId() == ui_thread &&
        read_local(record, &object, 8)) {
        for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
            uint64_t id;
            void *main_record, *second_record;
            if (object != actor_components[i] || !object || !read_local(object + 8, &id, 8) ||
                id != actor_ids[i]) {
                continue;
            }
            if (!read_local(object + 0x260, &main_record, 8) ||
                !read_local(object + 0x268, &second_record, 8)) {
                break;
            }
            if (record == main_record) {
                actor = i + 1;
                which = 0;
                break;
            }
            if (record == second_record) {
                actor = i + 1;
                which = 1;
                break;
            }
        }
        if (!actor && shape_docking) {
            for (unsigned i = 0; i < 2; i++) {
                uint64_t id;
                void *main_record, *second_record;
                if (!object || object != shape_dock_objects[i]) {
                    continue;
                }
                if (!read_local(object + 8, &id, 8) || id != shape_dock_ids[i] ||
                    !read_local(object + 0x260, &main_record, 8) ||
                    !read_local(object + 0x268, &second_record, 8)) {
                    ++shape_failures;
                    break;
                }
                if (record == main_record) {
                    actor = i + 13;
                    which = 0;
                    break;
                }
                if (record == second_record) {
                    actor = i + 13;
                    which = 1;
                    break;
                }
                if (shape_extra_role(i, record, &which)) {
                    actor = i + 13;
                } else {
                    ++shape_failures;
                }
                break;
            }
        }
    }
    if (!actor) {
        original(record, flag);
        return;
    }
    shape_sample *s = &shape_samples[actor - 1][which];
    if (s->tick != stats.issued) {
        s->tick = stats.issued;
        s->calls = 0;
    }
    ++s->calls;
    ++s->total_calls;
    ++shape_calls;
    s->flag = flag;
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    uint64_t *rng =
            tls && tls[0] ? (uint64_t *)((unsigned char *)tls[0] + X4_OFF_THREAD_STATE_RNG_STATE) : NULL;
    double time;
    if (!rng || !read_local((unsigned char *)tls[0] + 0x300, &time, 8) || !isfinite(time) ||
        !read_local((unsigned char *)record + 0x20, &holder, 8)) {
        ++shape_failures;
        original(record, flag);
        return;
    }
    memcpy(&s->time, &time, 8);
    shape_lifetime *lifetime = shape_lifetime_observe(actor, which, record, holder);
    shape_execute(original, s, actor, which, rng, record, holder, time, flag);
    if (lifetime) {
        lifetime->initialized = s->initialized;
    }
}

/* ---- The detour ---- */

/* One compare-and-swap of the entry's first eight bytes, so no thread runs half a patch. */
static int shape_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(SHAPE_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(SHAPE_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(SHAPE_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(SHAPE_ENTRY), 8);
    return actual == expected;
}
/* The fixed-tick DLL patches the same code: with it loaded the hook refuses. */
static int shape_install(int seed, int initial, int docking, int full) {
    if (full && !docking) {
        return 0;
    }
    if (!boot_mode || GetModuleHandleW(L"x4lan_fixedtick_64.dll") ||
        !hash_ok(X4P(SHAPE_ENTRY), 32, "95c3e58aa23320b393d50359ccc7f572d401e805e81855895fb46480cb988232")) {
        return 0;
    }
    if (!hash_ok(X4P(0xc0010), 227, "6ef0773000f2b5a6c8b881e0906902b68212df148ba99bb8ba6f6708062b4eb4") ||
        !hash_ok(X4P(0xcc220), 268, "5ead430da168fdfe1f4dfb0eb328b7dd6b04cf1dc6a5ee56ea3bcfb133916bd2")) {
        return 0;
    }
    if (docking &&
        (!seed || !initial ||
         !hash_ok(X4P(SHAPE_ENTRY), 138,
                  "8278ac79100ba088a0d26da942aefbfc9254e98b84c8c44d3807726250460321") ||
         !hash_ok(X4P(0xc2c00), 904, "ce34f4bbe700f06364ec545aaa2fe9e7be198c751ad0ed0e06239ecf0b56cdf4") ||
         !hash_ok(X4P(0xc2810), 996, "af541073310dc1a7ac2e0d773dd87c041c76021abbda46e9b6309e1ef4d4aee9"))) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 416) - (intptr_t)(X4P(SHAPE_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(384)) {
        return 0;
    }
    memcpy(&shape_original_word, X4P(SHAPE_ENTRY), 8);
    shape_patched_word = shape_original_word;
    unsigned char *patch = (unsigned char *)&shape_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!shape_swap(shape_original_word, shape_patched_word)) {
        return 0;
    }
    shape_seeded = seed;
    shape_initial = initial;
    shape_docking = docking;
    shape_dock_full = full;
    shape_installed = 1;
    return 1;
}
static void shape_restore(void) {
    if (!shape_installed) {
        return;
    }
    shape_restored = shape_swap(shape_patched_word, shape_original_word);
    if (shape_restored) {
        shape_installed = 0;
    }
}
