/* Pilot stock view: four simulation reads of the local camera's mode answer from the pilot's replayed view.
 * The camera decides FOV-scaled rotation, the engines' cockpit factor, the ship's own shape queries and
 * manual gun control. Each record carries its slot's view; every client answers these reads from it.
 * Turn on: with stock piloting (native_gate_pilot_stock = true, default); a changed site stops the session.
 * Limits: presentation readers (cockpit effects, HUD, UI) keep the local camera.
 * History: docs/native/history/pilot_stock_view.md */

/* How it works.
 * Three sites start with a five-byte jump to a trampoline on a page near the image; two calls are re-pointed.
 * A trampoline calls its stub with X4's register and stack state and jumps back to X4's own continuation.
 * A stub answers from this tick's replayed view: slot k's inside slot k's scope on the frame thread, else
 * slot 1's. Without a replayed record of this tick the view is neutral: cockpit, not floating, factor 1. */

/* Entry points (callers in players/input/pilot_native.h unless named).
 *   pview_install()                   first live pass of the pilot window, frame thread: trampolines, patches
 *   pview_intact()                    every later pass: sites and trampolines unchanged
 *   pview_uninstall()                 at the stop: X4's bytes back
 *   pview_sample(bits, fov, target)   pilot_stock capture: the capturing slot's view of this frame
 *   pview_replay(slot, tick, ...)     pilot_stock replay, path_release before the frame: a slot's view
 *   pview_of(slot, ...)               a slot's replayed view and soft target this tick (vpl_*, tests)
 *   vpl_slot_count / vpl_soft_target / vpl_external_view   determinism/attention/region_camera.h
 *   pview_status(out, size)           pilot_stock status: the view= and view_threads= fields
 *   pview_fov_stub .. pview_floating_stub   called by X4 through the trampolines
 *   pview_cas / pview_abs_jump / pview_mov_rax   patch helpers many other modules use
 * pnat_use_image fills pview_fn; pilot_slots sets pview_slot_player; pilot_present sets pview_slot_target. */

/* Switches.
 *   native_gate_pilot_stock   true (default): installed with stock piloting; no switch of its own
 * Stop: PSTK_STOP_REASON (pilot_stock.h), why "stock_view_install" or "stock_view_lost". */

/* ---- X4 code: the five sites and the functions the module calls ---- */

#define PVIEW_SITES 5u
#define PVIEW_PAGE 0x1000u
#define PVIEW_PATCH 5u /* the jump or call written; the rest of a site's first instruction is never reached */
enum {
    PVIEW_JUMP = 0,
    PVIEW_CALL = 1
};
enum {
    PVIEW_FOV = 0,
    PVIEW_ENGINE = 1,
    PVIEW_SHIP = 2,
    PVIEW_WEAPON = 3,
    PVIEW_MISSILE = 4
};
typedef struct {
    unsigned rva, length, kind, resume_a, resume_b;
    unsigned char original[7];
} pview_site;
// clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
/* A site's original bytes as the running build has them (x4/builds.h X4EXPECT). */
#define PVIEW_ORIGINAL(s) ((const unsigned char *)X4EXPECT((s)->rva,(s)->original,7))
static const pview_site pview_sites[PVIEW_SITES]={
    {0xd93052u,7,PVIEW_JUMP,0xd93087u,0,{0x48,0x8b,0x0d,0x9f,0x68,0xf8,0x02}},       /* mov rcx,[Universe] */
    {0x54efb5u,7,PVIEW_JUMP,0x54efd6u,0x54efdfu,{0x48,0x8b,0x05,0x3c,0xa9,0x7c,0x03}}, /* mov rax,[Universe] */
    {0x7d4d7au,7,PVIEW_JUMP,0x7d4eb5u,0x7d4d93u,{0x48,0x8b,0x88,0xd0,0x03,0x00,0x00}}, /* mov rcx,[rax+0x3d0] */
    {0x81bba3u,5,PVIEW_CALL,0x9fbf50u,0,{0xe8,0xa8,0x03,0x1e,0x00}},                  /* call 9fbf50 */
        // clang-format on
        {0x609440u, 5, PVIEW_CALL, 0x9fbf50u, 0, {0xe8, 0x0b, 0x2b, 0x3f, 0x00}}}; /* call 9fbf50 */
typedef struct {
    float (*fov)(void *); /* X4's FOV factor of a camera */
    unsigned char (*floating)(void); /* X4's floating-view test */
    uint64_t (*portable)(uint64_t); /* world_identity_portable */
} pview_fns;
static pview_fns pview_fn;

/* ---- State ---- */

static unsigned char *pview_page; /* the trampolines, 0x40 bytes per site */
static int pview_installed;
/* Each slot's replayed view of one tick, for every thread: bit 63 valid, 34..62 the tick's low 29 bits,
 * 33 floating, 32 cockpit, 0..31 the FOV factor's bits. */
static volatile LONG64 pview_state[PILOT_SLOTS];
static uint64_t pview_target_replay[PILOT_SLOTS], pview_target_tick[PILOT_SLOTS];
static volatile LONG64 pview_calls[PVIEW_SITES], pview_neutral, pview_samples, pview_unportable;
/* Calls per phase: 0 the frame thread simulating, 1 the main thread, 2 any other thread, 3 the frame thread
 * rendering. Phases 0..2 must be equal on every client; only rendering follows the camera. */
static volatile LONG64 pview_thread_calls[4][PVIEW_SITES];

/* ---- Views ---- */

static void pview_count(unsigned site) {
    DWORD thread = GetCurrentThreadId();
    unsigned phase = thread == ui_thread ? (render_rng_in_slot ? 3u : 0u) : thread == main_thread ? 1u : 2u;
    InterlockedIncrement64(&pview_calls[site]);
    InterlockedIncrement64(&pview_thread_calls[phase][site]);
}
#define PVIEW_TICK_MASK 0x1fffffffULL
static uint64_t pview_pack(uint64_t tick, unsigned char cockpit, unsigned char floating, float fov) {
    uint32_t bits;
    memcpy(&bits, &fov, 4);
    return 1ULL << 63 | (tick & PVIEW_TICK_MASK) << 34 | (uint64_t)(floating != 0) << 33 |
           (uint64_t)(cockpit != 0) << 32 | bits;
}
/* Slot s's view this tick (neutral without a replayed record of this tick). */
static void pview_of_slot(unsigned slot, unsigned char *cockpit, unsigned char *floating, float *fov) {
    uint64_t s = slot >= 1 && slot <= PILOT_SLOTS
                         ? (uint64_t)InterlockedCompareExchange64(&pview_state[slot - 1], 0, 0)
                         : 0;
    if ((s >> 63) && ((s >> 34) & PVIEW_TICK_MASK) == (stats.issued & PVIEW_TICK_MASK)) {
        uint32_t bits = (uint32_t)s;
        memcpy(fov, &bits, 4);
        *cockpit = (s >> 32) & 1;
        *floating = (s >> 33) & 1;
        return;
    }
    InterlockedIncrement64(&pview_neutral);
    *cockpit = 1;
    *floating = 0;
    *fov = 1.0f;
}
/* The view the current reader sees: the slot scope's on the frame thread inside one, else slot 1's. */
static void pview_now(unsigned char *cockpit, unsigned char *floating, float *fov) {
    unsigned slot = pstk_scope_slot && GetCurrentThreadId() == ui_thread ? pstk_scope_slot : 1u;
    pview_of_slot(slot, cockpit, floating, fov);
}

/* ---- The stubs the trampolines call (X4's register and stack state, Win64 ABI) ---- */

static float pview_fov_stub(void) {
    unsigned char c, f;
    float fov;
    pview_count(PVIEW_FOV);
    pview_now(&c, &f, &fov);
    return c ? fov : 1.0f;
}
static unsigned char pview_cockpit_stub(void) {
    unsigned char c, f;
    float fov;
    pview_count(PVIEW_ENGINE);
    pview_now(&c, &f, &fov);
    return c;
}
static unsigned char pview_external_stub(void) {
    unsigned char c, f;
    float fov;
    pview_count(PVIEW_SHIP);
    pview_now(&c, &f, &fov);
    return !c;
}
static unsigned char pview_floating_stub(void) {
    unsigned char c, f;
    float fov;
    pview_count(PVIEW_WEAPON);
    pview_now(&c, &f, &fov);
    return f;
}

/* ---- Sample and replay ---- */

/* The capturing slot's player when it is not X4's own (client k seated as its slot's player). */
static unsigned char *pview_slot_player;
static uint64_t pview_slot_target; /* the target this client selected for its slot (pilot_present) */
/* The capturing slot's view of this frame (capturing client, Lua, frame thread). */
static int pview_sample(unsigned char *bits, float *fov, uint64_t *target) {
    unsigned char *universe = NULL, *camera = NULL,
                  *player = pview_slot_player ? pview_slot_player : pnat_player();
    int mode = 0;
    uint64_t runtime = 0;
    if (!pview_fn.fov || !pview_fn.floating || !read_local(X4B(pnat_base, PNAT_UNIVERSE), &universe, 8) ||
        !universe || !read_local(universe + 0x3d0, &camera, 8) ||
        (camera && !read_local(camera + 0x868, &mode, 4))) {
        return 0;
    }
    unsigned char cockpit = !camera || !mode;
    *fov = camera && !mode ? pview_fn.fov(camera) : 1.0f;
    if (!isfinite(*fov)) {
        return 0;
    }
    *bits = (unsigned char)(cockpit | (pview_fn.floating() ? 2 : 0));
    *target = 0;
    if (pview_slot_player && !(uirep_families & UIREP_FAMILY_TARGET)) {
        runtime = pview_slot_target;
    } else if (player) {
        read_local(player + 0x6dd0, &runtime, 8);
    }
    if (runtime) {
        *target = pview_fn.portable ? pview_fn.portable(runtime) : 0;
        if (!*target) {
            *target = 1;
            InterlockedIncrement64(&pview_unportable);
        }
    }
    InterlockedIncrement64(&pview_samples);
    return 1;
}
/* The replayed view of tick t (path_release, before the frame). */
static void pview_replay(unsigned slot, uint64_t tick, int valid, unsigned char bits, float fov,
                         uint64_t target) {
    if (slot < 1 || slot > PILOT_SLOTS) {
        return;
    }
    if (valid) {
        InterlockedExchange64(&pview_state[slot - 1],
                              (LONG64)pview_pack(tick, bits & 1, (bits >> 1) & 1, fov));
        pview_target_replay[slot - 1] = target;
    } else {
        InterlockedExchange64(&pview_state[slot - 1], 0);
        pview_target_replay[slot - 1] = 0;
    }
    pview_target_tick[slot - 1] = tick;
}
/* For other modules (camera routing): slot's replayed view this tick; 0 = none. */
static int pview_of(unsigned slot, unsigned char *cockpit, unsigned char *floating, float *fov,
                    uint64_t *target) {
    if (slot < 1 || slot > PILOT_SLOTS || !pview_installed) {
        return 0;
    }
    pview_of_slot(slot, cockpit, floating, fov);
    *target = pview_target_tick[slot - 1] == stats.issued ? pview_target_replay[slot - 1] : 0;
    return 1;
}

/* Per-slot view inputs for the camera agent (native_gate_xs_camera): this tick's replayed records, the same
 * on every client. The soft target is a portable ID: 1 a target without one, 0 none. */
__attribute__((unused)) static unsigned vpl_slot_count(void) {
    return pnat_armed && pnat_mode == PNAT_MODE_STOCK && pview_installed ? pilot_slot_count : 0;
}
__attribute__((unused)) static uint64_t vpl_soft_target(unsigned k) {
    unsigned char cockpit, floating;
    float fov;
    uint64_t target = 0;
    return k >= 1 && k <= vpl_slot_count() && pview_of(k, &cockpit, &floating, &fov, &target) ? target : 0;
}
__attribute__((unused)) static int vpl_external_view(unsigned k) {
    unsigned char cockpit = 1, floating = 0;
    float fov;
    uint64_t target;
    return k >= 1 && k <= vpl_slot_count() && pview_of(k, &cockpit, &floating, &fov, &target) && !cockpit;
}

/* ---- Trampolines ---- */

static int32_t pview_rel(unsigned from_rva, const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4B(pnat_base, from_rva) + 5));
}
static unsigned char *pview_tramp(unsigned site) {
    return pview_page + site * 0x40u;
}
/* jmp [rip+0] followed by the 8-byte target. */
static unsigned pview_abs_jump(unsigned char *p, const void *target) {
    static const unsigned char jmp[6] = {0xff, 0x25, 0, 0, 0, 0};
    memcpy(p, jmp, 6);
    memcpy(p + 6, &target, 8);
    return 14;
}
/* mov rax, imm64. */
static unsigned pview_mov_rax(unsigned char *p, const void *value) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &value, 8);
    return 10;
}
/* The trampoline of one site (deterministic bytes, checked every pass). */
static void pview_write_tramp(unsigned site, unsigned char *p) {
    const pview_site *s = &pview_sites[site];
    unsigned n = 0;
    memset(p, 0xcc, 0x40);
    if (site == PVIEW_FOV) {
        /* call rax; mulss xmm11, xmm0; mulss xmm9, xmm0; then back to the block's continuation */
        static const unsigned char tail[12] = {0xff, 0xd0, 0xf3, 0x44, 0x0f, 0x59,
                                               0xd8, 0xf3, 0x44, 0x0f, 0x59, 0xc8};
        n += pview_mov_rax(p + n, (void *)pview_fov_stub);
        memcpy(p + n, tail, 12);
        n += 12;
        n += pview_abs_jump(p + n, X4B(pnat_base, s->resume_a));
    } else if (site == PVIEW_ENGINE) {
        /* call rax; test al, al; je: cockpit takes the first jump (the factor), else the second (past it) */
        static const unsigned char test[6] = {0xff, 0xd0, 0x84, 0xc0, 0x74, 0x0e};
        n += pview_mov_rax(p + n, (void *)pview_cockpit_stub);
        memcpy(p + n, test, 6);
        n += 6;
        n += pview_abs_jump(p + n, X4B(pnat_base, s->resume_a));
        n += pview_abs_jump(p + n, X4B(pnat_base, s->resume_b));
    } else if (site == PVIEW_SHIP) {
        /* mov rbx, rax keeps the Universe; call rax; test al, al; mov rax, rbx; external: the first jump */
        static const unsigned char save[3] = {0x48, 0x8b, 0xd8},
                                   test[9] = {0xff, 0xd0, 0x84, 0xc0, 0x48, 0x8b, 0xc3, 0x74, 0x0e};
        memcpy(p, save, 3);
        n = 3;
        n += pview_mov_rax(p + n, (void *)pview_external_stub);
        memcpy(p + n, test, 9);
        n += 9;
        n += pview_abs_jump(p + n, X4B(pnat_base, s->resume_a));
        n += pview_abs_jump(p + n, X4B(pnat_base, s->resume_b));
    } else { /* the call itself: jump to the stub, it returns to the caller */
        n += pview_abs_jump(p, (void *)pview_floating_stub);
    }
    (void)n;
}
/* The jump sites' trampolines call their stub in the function's own frame (rsp as at the site): their unwind
 * entries (x4/unwind.h). The call sites' trampolines only jump. */
static int pview_unwind(void) {
    for (unsigned i = 0; i < PVIEW_SITES; i++) {
        if (pview_sites[i].kind == PVIEW_JUMP &&
            !unwind_stub_add_in(pnat_base, "pilot_stock_view", pview_tramp(i), 0x40, pview_sites[i].rva, NULL,
                                0)) {
            return 0;
        }
    }
    return 1;
}
/* The bytes a site holds while patched. */
static void pview_patched_bytes(unsigned site, unsigned char *out) {
    const pview_site *s = &pview_sites[site];
    int32_t rel = pview_rel(s->rva, pview_tramp(site));
    out[0] = s->kind == PVIEW_CALL ? 0xe8 : 0xe9;
    memcpy(out + 1, &rel, 4);
}

/* ---- Install, check, restore ---- */

/* One 16-byte CAS: every site lies inside one aligned block. */
static int pview_cas(unsigned rva, const unsigned char *expected, const unsigned char *value, unsigned n) {
    unsigned char *block = X4B(pnat_base, (rva & ~15u));
    DWORD old, ignored;
    if (((rva + n - 1) & ~15u) != (rva & ~15u) || !VirtualProtect(block, 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 current, desired;
    memcpy(&current, (const void *)block, 16);
    desired = current;
    int ok = !memcmp((unsigned char *)&current + (rva & 15u), expected, n);
    if (ok) {
        memcpy((unsigned char *)&desired + (rva & 15u), value, n);
        ok = __sync_val_compare_and_swap((unsigned __int128 *)block, current, desired) == current;
    }
    VirtualProtect(block, 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), block, 16);
    return ok;
}
/* A page every site reaches with a rel32, searched outward from the first site in 64 KB steps. */
static unsigned char *pview_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4B(pnat_base, 0xd93052u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, PVIEW_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reachable = 1;
            for (unsigned i = 0; i < PVIEW_SITES; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4B(pnat_base, pview_sites[i].rva) + 5);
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
/* At the stop: X4's bytes back, last site first; a site already original is left alone. */
static int pview_uninstall(void) {
    int ok = 1;
    for (unsigned i = PVIEW_SITES; i-- > 0;) {
        const pview_site *s = &pview_sites[i];
        unsigned char patched[7];
        if (!pview_page) {
            break;
        }
        pview_patched_bytes(i, patched);
        if (!memcmp(X4B(pnat_base, s->rva), PVIEW_ORIGINAL(s), PVIEW_PATCH)) {
            continue;
        }
        if (!pview_cas(s->rva, patched, PVIEW_ORIGINAL(s), PVIEW_PATCH)) {
            ok = 0;
        }
    }
    if (ok) {
        pview_installed = 0;
        for (unsigned i = 0; i < PILOT_SLOTS; i++) {
            InterlockedExchange64(&pview_state[i], 0);
        }
    }
    return ok;
}
/* From the first pass of the session (frame thread, before the pass is released). */
static int pview_install(void) {
    if (pview_installed) {
        return 1;
    }
    for (unsigned i = 0; i < PVIEW_SITES; i++) {
        if (memcmp(X4B(pnat_base, pview_sites[i].rva), PVIEW_ORIGINAL(&pview_sites[i]),
                   pview_sites[i].length)) {
            return 0;
        }
    }
    if (!pview_page) {
        pview_page = pview_alloc_page();
    }
    if (!pview_page) {
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(pview_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    for (unsigned i = 0; i < PVIEW_SITES; i++) {
        pview_write_tramp(i, pview_tramp(i));
    }
    if (!VirtualProtect(pview_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pview_page, PVIEW_PAGE);
    if (!pview_unwind()) {
        return 0;
    }
    for (unsigned i = 0; i < PILOT_SLOTS; i++) {
        InterlockedExchange64(&pview_state[i], 0);
    }
    pview_installed = 1;
    for (unsigned i = 0; i < PVIEW_SITES; i++) {
        unsigned char patched[7];
        pview_patched_bytes(i, patched);
        if (!pview_cas(pview_sites[i].rva, PVIEW_ORIGINAL(&pview_sites[i]), patched, PVIEW_PATCH)) {
            pview_uninstall();
            pview_installed = 0;
            return 0;
        }
    }
    return 1;
}
/* Every later pass: each site and each trampoline byte for byte as written. */
static int pview_intact(void) {
    if (!pview_installed || !pview_page) {
        return 0;
    }
    for (unsigned i = 0; i < PVIEW_SITES; i++) {
        unsigned char patched[7], tramp[0x40];
        pview_patched_bytes(i, patched);
        pview_write_tramp(i, tramp);
        if (memcmp(X4B(pnat_base, pview_sites[i].rva), patched, PVIEW_PATCH) ||
            memcmp(pview_tramp(i), tramp, 0x40)) {
            return 0;
        }
    }
    return 1;
}

/* ---- Status: view=installed/fov/engine/ship/weapon/neutral/samples/unportable view_threads= ---- */

static int pview_status(char *out, size_t capacity) {
    int n = snprintf(out, capacity, " view=%d/%lld/%lld/%lld/%lld/%lld/%lld/%lld", pview_installed,
                     (long long)pview_calls[PVIEW_FOV], (long long)pview_calls[PVIEW_ENGINE],
                     (long long)pview_calls[PVIEW_SHIP], (long long)pview_calls[PVIEW_WEAPON],
                     (long long)pview_neutral, (long long)pview_samples, (long long)pview_unportable);
    for (unsigned t = 0; n > 0 && (size_t)n < capacity && t < 4; t++) {
        int more = snprintf(out + n, capacity - (size_t)n, "%s%lld/%lld/%lld/%lld",
                            t ? "," : " view_threads=", (long long)pview_thread_calls[t][PVIEW_FOV],
                            (long long)pview_thread_calls[t][PVIEW_ENGINE],
                            (long long)pview_thread_calls[t][PVIEW_SHIP],
                            (long long)pview_thread_calls[t][PVIEW_WEAPON]);
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
