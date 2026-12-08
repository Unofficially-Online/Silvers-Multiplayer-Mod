/* Join part: the MODULES section (which armed module the package carries) and CUEI (the save's cue
 * ordinals, read at the table's clear). Included by session/join/join.h only. */

/* ---- The module audit (the MODULES section) ---- */

typedef struct {
    const char *name;
    int armed;
    const char *status;
} join_module;
static unsigned join_audit(join_tables *t) {
    /* status: serialized (in the package), superseded (a load-time draw the package overwrites), stateless
     * (per-tick keys or a flag: no state carries from one tick to the next), unsupported (state the package
     * lacks), unaudited (not classified yet: a strict join refuses it). */
    const join_module modules[] = {
            {"world_identities", world_identity_installed, "serialized"},
            {"created_identities", (int)created_armed, "serialized"},
            {"portable_created", (int)world_portable_created, "stateless"},
            {"runtime_ids", rid_mode != 0, rid_mode == RID_SET ? "serialized" : "stateless"},
            {"ai_wait_rng", ai_wait_armed, "superseded"},
            {"md_resume_rng", md_resume_armed, "superseded"},
            {"ai_schedule", ai_sched_armed,
             "unsupported"}, /* the Gravidar round-robin cursor is not captured */
            {"boot_hold", boot_hold_armed, "unaudited"},
            {"md_timed_rng", md_timed_armed, "unaudited"},
            {"script_rng", script_rng_armed, "unaudited"},
            {"job_rng", job_rng_installed, "unaudited"},
            {"find_order", find_order_armed, "unaudited"},
            {"region_rng", region_rng_armed, "serialized"},
            /* per-tick keys; the damage fields' pass times are REGION (v4) */
            {"spawn_rng", spawn_rng_armed, "unaudited"},
            {"gravidar_deadlines", gdl_armed, "unaudited"},
            {"speech_time", speech_time_armed, "unaudited"},
            {"event_order", event_order_armed, "unaudited"},
            {"event_rng", event_rng_armed, "unaudited"},
            /* Version 3: attention levels and dues (ATTN), the first-call tables of attention_all and the
             * fixture (KEYS 1, 4); the navigation dues and banks (NAV), the fixture's first refresh and the
             * cadence's tables (KEYS 5, 2, 3). */
            {"attention", attention_installed, "serialized"},
            {"nav", nav_installed, "serialized"},
            {"nav_cadence", nav_cadence_installed, "serialized"},
            {"nav_player", nav_player_installed, "unaudited"},
            {"nav_octree", noct_installed, "unaudited"},
            {"nav_mesh", nmesh_installed, "unaudited"},
            {"mass_traffic", mt_installed, "unaudited"},
            {"character_play", cplay_installed,
             "stateless"}, /* per-tick keys; the loads make residency alike */
            {"region_camera", rc_installed, "unaudited"},
            {"view_points", view_installed, "unaudited"},
            {"hybrid", hyb_armed, "unaudited"},
            {"travel", travel_installed, "unaudited"},
            {"path_parallel", ppar_installed, "stateless"}, /* the walk is retaken every pass */
            {"travel_snapshot", tsnap_installed, "unaudited"},
            {"path_determinism", path_det_mask != 0, "serialized"},
            {"pilot", pilot_armed, "unaudited"},
            {"command_order", co_armed, "unaudited"},
            {"bullet_cadence", bullet_cadence_installed, "unaudited"},
            {"speak_timer", speak_timer_installed, "unaudited"},
            {"render_rng", render_rng_installed, "unaudited"},
            {"weapon_fire", wfire_installed, "unaudited"},
            {"engine_rng", erng_installed, "unaudited"},
            {"build_rng", brng_installed, "unaudited"},
            {"ship_sound", ss_installed, "unaudited"},
            {"draw_watch", dw_armed || dw_frame_armed, "unaudited"},
            {"player_timer", pt_installed, "unaudited"},
            {"hazard_check", hzc_installed, "stateless"},
            {"warp_rng", wr_installed, "unaudited"},
            {"transition_rows", trr_installed, "unaudited"},
            {"tempzone_order", tz_installed, "unaudited"},
            {"gravidar_wide", gwide_active, "unaudited"},
            {"camera_offset", camoff_applied, "unaudited"},
            {"camera_anchor", camfol_applied, "unaudited"},
            {"ui_cargo", uic_installed, "unaudited"},
            {"supply_rows", spr_installed, "unaudited"},
            {"ui_lazy", ul_installed, "unaudited"},
            {"portable_math", pmath_installed, "unaudited"},
            {"exact_reciprocal", xrcp_installed, "unaudited"},
            {"fp_env", fpenv_installed, "unaudited"},
            {"decimal", pdec_installed, "unaudited"},
            {"path_budget", pbud_installed, "serialized"},
            {"path_transforms", ptf_installed, "unaudited"},
            {"body_pose", bpose_installed, "unaudited"},
            {"supply_wants", sw_installed, "unaudited"},
            {"loadout_order", ll_installed, "unaudited"},
            {"order_canon", oc_installed, "unaudited"},
            {"pick_order", po_installed, "unaudited"},
            {"macro_arena", ma_installed, "unaudited"},
            {"economy_load", eco_installed, "unaudited"},
            {"fp_redirect", fr_installed, "unaudited"},
            {"physics_trace", ptrace_installed, "unaudited"},
            {"body_order", border_installed, "unaudited"},
            {"shape_order", sorder_installed, "unaudited"},
            {"radar", radar_installed, "unaudited"},
            {"gravidar", gravidar_installed, "unaudited"},
            {"interrupt", interrupt_installed || interrupt_event_installed, "unaudited"},
            {"damage", damage_installed, "unaudited"},
            {"contact", contact_installed, "unaudited"},
            {"ai", ai_seeded, "unaudited"},
            {"agent", agent_seeded, "unaudited"},
            {"ship", ship_seeded, "unaudited"},
            {"weapon", weapon_seeded, "unaudited"},
            {"params", params_installed, "unaudited"},
            {"velocity", velocity_installed, "unaudited"},
            {"shape", shape_installed, "unaudited"},
            {"bullet", bullet_installed, "unaudited"},
            {"death", death_installed, "unaudited"},
            {"mass", mass_installed, "unaudited"},
            {"flight", flight_installed, "unaudited"},
            {"spline", spline_installed, "unaudited"},
    };
    free(t->modules);
    t->modules = NULL;
    t->modules_len = 0;
    t->nmodules = 0;
    join_buf b = {0};
    unsigned bad = 0;
    char line[96];
    for (size_t i = 0; i < sizeof(modules) / sizeof(*modules); i++) {
        if (!modules[i].armed) {
            continue;
        }
        int n = snprintf(line, sizeof(line), "%s=%s\n", modules[i].name, modules[i].status);
        join_put(&b, line, (size_t)n);
        ++t->nmodules;
        if (!strcmp(modules[i].status, "unsupported") || !strcmp(modules[i].status, "unaudited")) {
            ++bad;
        }
    }
    t->modules = (char *)b.data;
    t->modules_len = b.size;
    t->gate.unsupported = bad;
    return bad;
}

/* ---- CUEI: the cue ordinals of the join save ---- */

/* CUEI's capture inside the save, which numbers what it writes: the table's cue entries, by ordinal. */
#define JOIN_CUEI_TABLE 0x31be0c0u
#define JOIN_CUEI_TYPE 0x5cu
#define JOIN_CUEI_POINTER 0xb0u /* the table's pointer is the cue's */
static unsigned char *join_cuei_table_test; /* tests: a synthetic header */
static uint32_t join_cuei_seen, join_cuei_other, join_cuei_cap;
static int join_cuei_cmp(const void *a, const void *b) {
    const uint32_t x = ((const join_cuei_rec *)a)->ordinal, y = ((const join_cuei_rec *)b)->ordinal;
    return x < y ? -1 : x > y;
}
static int join_capture_cuei(join_tables *t) {
    unsigned char *header = join_cuei_table_test ? join_cuei_table_test : X4P(JOIN_CUEI_TABLE), *node = NULL;
    uint64_t size = 0;
    uint32_t cap = 0;
    join_cuei_seen = join_cuei_other = 0;
    if (!join_read(header + 0x28, &size, 8) || !size || size > 16000000u ||
        !join_read(header + 0x20, &node, 8)) {
        return 1;
    }
    for (uint64_t i = 0; i < size && node && node != header; i++, node = join_evq_next(node)) {
        uint32_t type = 0, ordinal = 0;
        unsigned char *p = NULL;
        uintptr_t vt = 0;
        uint64_t runtime = 0;
        ++join_cuei_seen;
        if (!join_read(node + 0x20, &type, 4) || type != JOIN_CUEI_TYPE || !join_read(node + 0x28, &p, 8) ||
            !p || !join_read(node + 0x30, &ordinal, 4) || !join_read(p - JOIN_CUEI_POINTER, &vt, 8) ||
            vt != (uintptr_t)X4P(JOIN_CUE_VTABLE) || !join_read(p - JOIN_CUEI_POINTER + 8, &runtime, 8) ||
            !runtime) {
            ++join_cuei_other;
            continue;
        }
        const join_cuei_rec r = {runtime, ordinal, 0};
        if (!JOIN_PUSH(t->cuei, t->ncuei, cap, r)) {
            return 0;
        }
    }
    if (t->ncuei > 1) {
        qsort(t->cuei, t->ncuei, sizeof(*t->cuei), join_cuei_cmp);
        uint32_t out = 1;
        for (uint32_t i = 1; i < t->ncuei; i++) {
            if (t->cuei[i].ordinal != t->cuei[out - 1].ordinal) {
                t->cuei[out++] = t->cuei[i];
            }
        }
        t->ncuei = out;
    }
    return 1;
}
/* The table is empty after the save: Save builds it, the writers fill it, and this function clears it at the
 * save's end (it has no other callers). So the capture runs at its entry: one int3 there, armed for the join
 * save alone on the saving thread. The handler puts the byte back, reads the table and resumes; the byte is
 * back before the save returns. */
#define JOIN_CUEI_CLEAR 0xcbdc30u
static const unsigned char join_cuei_clear_bytes[8] = {0x4c, 0x8b, 0xdc, 0x53, 0x48, 0x83, 0xec, 0x60};
static volatile LONG join_cuei_bp_state; /* 0 idle, 1 armed, 2 hit, 3 refused */
static join_cuei_rec *join_cuei_pending;
static uint32_t join_cuei_npending;
#ifndef JOIN_OWN_PLATFORM
static LONG CALLBACK join_cuei_bp_handler(EXCEPTION_POINTERS *e) {
    unsigned char *at = (unsigned char *)e->ExceptionRecord->ExceptionAddress;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT || at != X4P(JOIN_CUEI_CLEAR)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (InterlockedCompareExchange(&join_cuei_bp_state, 2, 1) != 1) {
        if (InterlockedCompareExchange(&join_cuei_bp_state, 2, 2) == 2) {
            e->ContextRecord->Rip = (DWORD64)(uintptr_t)at;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    DWORD old, ignored;
    if (VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) {
        *at = join_cuei_clear_bytes[0];
        VirtualProtect(at, 1, old, &ignored);
    }
    FlushInstructionCache(GetCurrentProcess(), at, 1);
    join_tables t;
    memset(&t, 0, sizeof(t));
    if (join_capture_cuei(&t)) {
        join_cuei_pending = t.cuei;
        join_cuei_npending = t.ncuei;
    } else {
        free(t.cuei);
    }
    e->ContextRecord->Rip = (DWORD64)(uintptr_t)at;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void join_cuei_bp_arm(void) {
    static PVOID handler;
    unsigned char *at = X4P(JOIN_CUEI_CLEAR);
    DWORD old, ignored;
    free(join_cuei_pending);
    join_cuei_pending = NULL;
    join_cuei_npending = 0;
    if (!join_cue_ids_on) {
        InterlockedExchange(&join_cuei_bp_state, 0);
        return;
    }
    if (memcmp(at, join_cuei_clear_bytes, sizeof(join_cuei_clear_bytes)) ||
        (!handler && !(handler = AddVectoredExceptionHandler(1, join_cuei_bp_handler))) ||
        !VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) {
        InterlockedExchange(&join_cuei_bp_state, 3);
        return;
    }
    InterlockedExchange(&join_cuei_bp_state, 1);
    *at = 0xcc;
    VirtualProtect(at, 1, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), at, 1);
}
/* After the save: the byte back if the save never reached its end's clear. */
static void join_cuei_bp_disarm(void) {
    unsigned char *at = X4P(JOIN_CUEI_CLEAR);
    DWORD old, ignored;
    if (InterlockedCompareExchange(&join_cuei_bp_state, 0, 1) == 1 &&
        VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) {
        *at = join_cuei_clear_bytes[0];
        VirtualProtect(at, 1, old, &ignored);
        FlushInstructionCache(GetCurrentProcess(), at, 1);
    }
}
#else
static void join_cuei_bp_arm(void) {
}
static void join_cuei_bp_disarm(void) {
}
#endif
/* The joiner: the session's runtime ID of the loaded cue the save numbered ordinal; 0 unknown. */
static uint64_t join_cuei_runtime(uint32_t ordinal) {
    uint32_t lo = 0, hi = join_rx.t.ncuei;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2;
        if (join_rx.t.cuei[mid].ordinal < ordinal) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < join_rx.t.ncuei && join_rx.t.cuei[lo].ordinal == ordinal ? join_rx.t.cuei[lo].runtime : 0;
}
