/* Move RNG, part: the keyed Move of NPC, SignalLeak and Player, its arming, and its rows. */

/* ---- Sites ---- */

static void mrng_npc(void *self);
static void mrng_leak(void *self);
static void *mrng_wrapper(unsigned site) {
    return site ? (void *)mrng_leak : (void *)mrng_npc;
}

static int mrng_pins(void) {
    for (unsigned i = 0; i < MRNG_SITES; i++) {
        void *slot = NULL;
        if (!hash_ok(X4P(mrng_sites[i].target), MRNG_HEAD, mrng_sites[i].sha) ||
            !read_local(X4P(mrng_sites[i].vtable) + MRNG_SLOT, &slot, 8)) {
            return 0;
        }
        if (slot != (void *)(X4P(mrng_sites[i].target)) && !(mrng_installed && mrng_swapped[i])) {
            return 0;
        }
    }
    return 1;
}

/* ---- The keyed Move ---- */

/* One Move: the original with the object's own word for this tick. */
static void mrng_run(unsigned site, mrng_fn original, uint64_t *rng, void *self) {
    InterlockedIncrement64(&mrng_calls[site]);
    if (!rng || !InterlockedCompareExchange(&mrng_active, 0, 0) || !stats.active || boot_phase != 3 ||
        !stats.issued) {
        original(self);
        return;
    }
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&mrng_foreign);
        original(self);
        return;
    }
    if (mrng_tick != stats.issued) {
        mrng_tick = stats.issued;
        memset(mrng_ordinal, 0, sizeof(mrng_ordinal));
    }
    uint64_t runtime = 0, id = 0, ordinal = 0;
    unsigned klass = 0;
    if (read_local((unsigned char *)self + 8, &runtime, 8) && runtime) {
        id = world_identity_key(runtime, &klass);
    }
    if (!id && mrng_fallback) {
        id = mrng_fallback;
    }
    if (!id) {
        ordinal = ++mrng_ordinal[site];
        InterlockedIncrement64(&mrng_unkeyed);
    }
    const uint64_t saved = *rng, seed = lockstep_seed(MRNG_DOMAIN, stats.issued, id, site, ordinal, klass);
    *rng = seed;
    const int body =
            site != 1; /* an NPC or a player: its body's clock is the simulation's inside this Move */
    const uint64_t alt = runtime ? BCLK_RUNTIME_TAG | (runtime & BCLK_RUNTIME_MASK)
                                 : 0; /* a body without a portable ID: its runtime key */
    void *const outer_self = bclk_self;
    const unsigned outer_site = bclk_site;
    const uint64_t outer_alt = bclk_alt;
    if (body) {
        bclk_npc = id ? id : alt;
        bclk_alt = alt;
        bclk_inside = 1;
        bclk_self = self;
        bclk_site = site;
    }
    __try {
        original(self);
    } __finally {
        if (body) {
            bclk_inside = 0;
            bclk_self = outer_self;
            bclk_site = outer_site;
            bclk_alt = outer_alt;
        }
        const uint64_t exit = *rng;
        *rng = saved;
        const uint32_t draws = actor_all_steps(seed, exit);
        if (draws == UINT32_MAX) {
            InterlockedIncrement64(&mrng_unknown);
        } else if (draws) {
            InterlockedIncrement64(&mrng_drew[site]);
            InterlockedAdd64(&mrng_draws[site], draws);
        }
        if (draws && mrng_ring && InterlockedCompareExchange(&mrng_rows_on, 0, 0)) {
            unsigned char *parent = NULL;
            uint64_t parent_runtime = 0, parent_id = 0;
            unsigned parent_class = 0;
            if (x4_component_read_parent_at((unsigned char *)self, &parent, 8) && parent &&
                read_local(parent + 8, &parent_runtime, 8) && parent_runtime) {
                parent_id = world_identity_key(parent_runtime, &parent_class);
            }
            const LONG64 index = InterlockedIncrement64(&mrng_row_cursor) - 1;
            mrng_ring[(uint64_t)index % MRNG_ROWS] = (mrng_row_t){stats.issued, id, parent_id, draws, site};
        }
        if (AbnormalTermination()) {
            InterlockedIncrement64(&mrng_failures);
        }
    }
}

static void pfppl_refresh(void); /* players/on_foot/pilot_foot_people.h */
static __attribute__((noinline)) void mrng_npc(void *self) {
    pfppl_refresh();
    mrng_run(0, mrng_original_override ? mrng_original_override : (mrng_fn)(X4P(mrng_sites[0].target)),
             actor_all_tls_rng(), self);
}

/* players/player_timer.h: a Player's Move in an admitted frame. fallback: an ID for a player without a
 * portable one (a slot's player made by the gate), the same on every client. */
static void mrng_player(mrng_fn original, void *self, uint64_t fallback) {
    mrng_fallback = fallback;
    __try {
        mrng_run(MRNG_PLAYER, original, actor_all_tls_rng(), self);
    } __finally {
        mrng_fallback = 0;
    }
}

static __attribute__((noinline)) void mrng_leak(void *self) {
    mrng_run(1, mrng_original_override ? mrng_original_override : (mrng_fn)(X4P(mrng_sites[1].target)),
             actor_all_tls_rng(), self);
}

/* ---- Arm and give back ---- */

/* Give every entry we hold back; 1 when none is left. */
static int mrng_unswap(void) {
    int all = 1;
    for (unsigned i = 0; i < MRNG_SITES; i++) {
        if (mrng_swapped[i]) {
            if (script_rng_slot_swap(mrng_sites[i].vtable + MRNG_SLOT, mrng_wrapper(i),
                                     X4P(mrng_sites[i].target))) {
                mrng_swapped[i] = 0;
            } else {
                all = 0;
            }
        }
    }
    return all;
}

/* Before the first admitted frame, on the simulation thread; an identical rerun answers 1. */
static int mrng_arm(void) {
    if (mrng_installed) {
        return stats.active;
    }
    if (!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!mrng_pins()) {
        mrng_stage = "pins";
        return 0;
    }
    memset((void *)mrng_calls, 0, sizeof(mrng_calls));
    memset((void *)mrng_drew, 0, sizeof(mrng_drew));
    memset((void *)mrng_draws, 0, sizeof(mrng_draws));
    mrng_unkeyed = mrng_foreign = mrng_unknown = mrng_failures = 0;
    mrng_tick = UINT64_MAX;
    InterlockedExchange(&mrng_active, 1);
    mrng_installed = 1;
    for (unsigned i = 0; i < MRNG_SITES; i++) {
        if (!script_rng_slot_swap(mrng_sites[i].vtable + MRNG_SLOT, X4P(mrng_sites[i].target),
                                  mrng_wrapper(i))) {
            InterlockedExchange(&mrng_active, 0);
            mrng_unswap();
            mrng_installed = 0;
            mrng_stage = "slot";
            return 0;
        }
        mrng_swapped[i] = 1;
    }
    mrng_restored = 0;
    mrng_stage = "armed";
    return 1;
}

/* ---- Rows ---- */

static int mrng_rows_arm(void) {
    if (!mrng_installed) {
        return 0;
    }
    if (!mrng_ring) {
        mrng_ring =
                VirtualAlloc(NULL, sizeof(mrng_row_t) * MRNG_ROWS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        SESSION_BUFFER(mrng_ring);
    }
    if (!mrng_ring) {
        return 0;
    }
    InterlockedExchange(&mrng_rows_on, 1);
    return 1;
}

static int mrng_row_text(uint64_t index, char *out, size_t capacity) {
    const LONG64 cursor = InterlockedCompareExchange64(&mrng_row_cursor, 0, 0);
    if (!mrng_ring || (LONG64)index >= cursor) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    if (cursor > (LONG64)MRNG_ROWS && index < (uint64_t)(cursor - (LONG64)MRNG_ROWS)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
    } else {
        const mrng_row_t *r = &mrng_ring[index % MRNG_ROWS];
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_text(&row, "class", r->site < MRNG_SITES ? mrng_sites[r->site].name : "player");
        status_hex64(&row, "id", r->id);
        status_hex64(&row, "parent", r->parent);
        status_uint(&row, "draws", r->draws);
    }
    return status_end(&row);
}
