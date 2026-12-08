/* CPU home: runs this X4 on the cores with the largest L3 cache (AMD X3D), where its step is faster.
 * Optionally it also gives the simulation thread a core of its own.
 * Turn on: native_gate_cpu_home = true (session default) or 'any'; native_gate_cpu_core (excluded, off).
 * Limits: wall-clock only; it leaves one L3, equal L3s, under 6 cores and a hand-set affinity alone.
 * History: docs/native/history/cpu_home.md */

/* How it works.
 * Where the largest L3 is at least half as large again as the next, the process gets its processors as its
 * default CPU sets (SetProcessDefaultCpuSets: this process only, gone with it).
 * Several X4 of ours on one PC share a list (Local\x4mp-cpu-home-2): one owns the large cache, and an X4
 * whose step has been longer than the owner's for a while takes it over.
 * With native_gate_cpu_core the process leaves one fast core out, the simulation thread's ideal one. */

/* Entry points (callers in core/gate.c).
 *   chome_arm(home, own)     gate.cpu_home(...): the probe after the start (UI thread)
 *   chome_tick()             every gate tick (main thread): a look each CHOME_POLL_MS or 256-step turn
 *   chome_restore()          at the stop
 *   chome_status(out, size)  gate.cpu_home_status()
 *   chome_pick, chome_role, chome_owner, chome_core_pick, chome_ids: pure, the tests call them */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_cpu_home   true (default) | 'any' (a measurement: the first of equal caches)
 *   native_gate_cpu_core   true | 'turns' (on and off for 256 steps in turn); excluded, off */

/* ---- Constants and state ---- */

#define CHOME_CACHES 16u
#define CHOME_PIDS 8u
#define CHOME_MIN_CORES 6u
#define CHOME_OWN_MIN_CORES 8u
#define CHOME_POLL_MS 2000u
typedef struct {
    uint64_t mask;
    uint32_t bytes;
} chome_cache;
typedef struct {
    uint64_t mask;
    unsigned speed;
} chome_core;        /* a core's logical processors, Windows' efficiency class */
typedef struct {
    volatile LONG pid[CHOME_PIDS], busy[CHOME_PIDS], owner, changed;
} chome_shared;   /* busy: us a step; changed: GetTickCount */
#define CHOME_SLOWER_PCT 115
#define CHOME_SLOWER_LOOKS 5
#define CHOME_HOLD_MS 30000
static volatile LONG64
        rmid_busy_mean_us; /* presentation/render/render_midstep.h: this X4's own work for a step, smoothed */
typedef BOOL(WINAPI *chome_info_fn)(void *, ULONG, PULONG, HANDLE, ULONG);
typedef BOOL(WINAPI *chome_set_fn)(HANDLE, const ULONG *, ULONG);
static chome_shared *chome_list;
static chome_set_fn chome_set, chome_set_thread;
static ULONG chome_id[64]; /* the CPU set of each logical processor (0: none) */
static uint64_t chome_all; /* every logical processor */
static chome_cache chome_home; /* the large cache (mask 0: none) */
static uint32_t chome_next_bytes;
static chome_core chome_cores[64];
static unsigned chome_core_count, chome_home_cores, chome_fast_cores;
static unsigned chome_x4s, chome_looks;
static LONG chome_busy;
static int chome_own; /* native_gate_cpu_core: 0 off, 1 on, 2 turns */
static int chome_armed,
        chome_role_now = -2; /* -2 none yet, -1 every processor, 0 the large cache, 1 the others */
static uint64_t chome_core_now,
        chome_base_now; /* the simulation thread's core (0: none), the processors the process has */
static DWORD chome_thread, chome_ideal; /* whose core it is, and the ideal processor it had */
static ULONGLONG chome_polled;
static uint64_t chome_turn;
static volatile LONG chome_moves, chome_core_moves;
static const char *chome_stage = "off";

/* ---- Policy (pure, tested) ---- */

/* The home among n L3 caches: its index, or -1. */
static int chome_pick(const chome_cache *c, unsigned n, int any, uint32_t *next) {
    if (n < 2) {
        return -1;
    }
    unsigned best = 0;
    for (unsigned i = 1; i < n; i++) {
        if (c[i].bytes > c[best].bytes) {
            best = i;
        }
    }
    uint32_t second = 0;
    for (unsigned i = 0; i < n; i++) {
        if (i != best && c[i].bytes > second) {
            second = c[i].bytes;
        }
    }
    if (next) {
        *next = second;
    }
    return any || (uint64_t)c[best].bytes * 2u >= (uint64_t)second * 3u ? (int)best : -1;
}
/* What the process `me` gets among the n live X4 of the list, with the large cache's owner. */
static int chome_role(unsigned n, LONG owner, LONG me) {
    return n <= 1 || owner == me ? 0 : n == 2 ? 1 : -1;
}
/* The large cache's owner after a look: a dead one's place goes to the lowest process ID; an X4 slower for
 * long enough takes it over. looks: how often in a row this X4 has been the slower one. */
static LONG chome_owner(const LONG *pids, const LONG *busy, unsigned n, LONG owner, LONG me, unsigned held_ms,
                        unsigned *looks) {
    LONG lowest = me, owner_busy = 0, my_busy = 0;
    int alive = 0;
    for (unsigned i = 0; i < n; i++) {
        if (pids[i] < lowest) {
            lowest = pids[i];
        }
        if (pids[i] == owner) {
            alive = 1;
            owner_busy = busy[i];
        }
        if (pids[i] == me) {
            my_busy = busy[i];
        }
    }
    if (!alive) {
        *looks = 0;
        return lowest;
    }
    if (owner == me || !owner_busy || (int64_t)my_busy * 100 <= (int64_t)owner_busy * CHOME_SLOWER_PCT) {
        *looks = 0;
        return owner;
    }
    if (++*looks < CHOME_SLOWER_LOOKS || held_ms < CHOME_HOLD_MS) {
        return owner;
    }
    *looks = 0;
    return me;
}
/* The simulation thread's core for the place-th X4: the fastest cores inside base, not processor 0's, from
 * the third on (Windows puts interrupts and what it starts on the first). 0: none. */
static uint64_t chome_core_pick(const chome_core *c, unsigned n, uint64_t base, unsigned place) {
    unsigned top = 0, count = 0;
    uint64_t found[64];
    for (unsigned i = 0; i < n; i++) {
        if ((c[i].mask & ~base) == 0 && c[i].speed > top) {
            top = c[i].speed;
        }
    }
    for (unsigned i = 0; i < n; i++) {
        if ((c[i].mask & ~base) == 0 && c[i].speed == top && !(c[i].mask & 1u)) {
            found[count++] = c[i].mask;
        }
    }
    return count < 4 ? 0 : found[(2u + place) % count];
}

/* ---- Reading the processor and the other X4 ---- */

static int chome_alive(LONG pid) {
    if ((DWORD)pid == GetCurrentProcessId()) {
        return 1;
    }
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid);
    if (!h) {
        return 0;
    }
    const int alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return alive;
}
static int chome_caches(chome_cache *c, unsigned *n) {
    *n = chome_core_count = 0;
    DWORD size = 0;
    GetLogicalProcessorInformationEx(RelationAll, NULL, &size);
    if (!size || size > (1u << 20)) {
        return 0;
    }
    unsigned char *b = (unsigned char *)HeapAlloc(GetProcessHeap(), 0, size);
    if (!b) {
        return 0;
    }
    int ok = GetLogicalProcessorInformationEx(RelationAll, (SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *)b,
                                              &size);
    for (DWORD o = 0; ok && o < size;) {
        const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *p =
                (const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *)(b + o);
        if (!p->Size) {
            break;
        }
        if (p->Relationship == RelationCache && p->Cache.Level == 3 && *n < CHOME_CACHES) {
            c[*n].mask = (uint64_t)p->Cache.GroupMask.Mask;
            c[*n].bytes = p->Cache.CacheSize;
            ++*n;
        }
        if (p->Relationship == RelationProcessorCore && chome_core_count < 64) {
            chome_cores[chome_core_count].mask = (uint64_t)p->Processor.GroupMask[0].Mask;
            chome_cores[chome_core_count++].speed =
                    ((const unsigned char *)&p->Processor)[1]; /* EfficiencyClass */
        }
        o += p->Size;
    }
    HeapFree(GetProcessHeap(), 0, b);
    return ok;
}
static ULONG chome_ids(uint64_t mask, ULONG *out) {
    ULONG n = 0;
    for (unsigned lp = 0; lp < 64; lp++) {
        if ((mask >> lp) & 1u && chome_id[lp]) {
            out[n++] = chome_id[lp];
        }
    }
    return n;
}

/* ---- Applying CPU sets ---- */

static int chome_process(uint64_t mask) {
    ULONG ids[64];
    const ULONG n = chome_ids(mask, ids);
    return mask == chome_all ? chome_set(GetCurrentProcess(), NULL, 0)
                             : n && chome_set(GetCurrentProcess(), ids, n);
}
/* The simulation thread keeps every processor of base and takes core as its ideal one; core 0: as X4 left it.
 */
static int chome_simulation(uint64_t base, uint64_t core) {
    if (!chome_set_thread) {
        return 0;
    }
    if (!core && !chome_thread) {
        return 1;
    }
    const DWORD id = core ? ui_thread : chome_thread;
    HANDLE h = id ? OpenThread(THREAD_SET_LIMITED_INFORMATION | THREAD_SET_INFORMATION |
                                       THREAD_QUERY_INFORMATION,
                               FALSE, id)
                  : NULL;
    if (!h) {
        if (!core) {
            chome_thread = 0;
        }
        return !core;
    }
    ULONG ids[64];
    const ULONG n = core ? chome_ids(base, ids) : 0;
    int ok = chome_set_thread(h, core ? ids : NULL, n);
    if (ok && core) {
        unsigned lp = 0;
        while (!((core >> lp) & 1u)) {
            lp++;
        }
        const DWORD was = SetThreadIdealProcessor(h, lp);
        if (was != (DWORD)-1 && chome_thread != id) {
            chome_thread = id;
            chome_ideal = was;
        }
    }
    if (!core) {
        if (chome_ideal < 64) {
            SetThreadIdealProcessor(h, chome_ideal);
        }
        chome_thread = 0;
    }
    CloseHandle(h);
    return ok;
}
static void chome_apply(int role, unsigned place) {
    const uint64_t base = !chome_home.mask || role < 0 ? chome_all
                          : role                       ? chome_all & ~chome_home.mask
                                                       : chome_home.mask;
    const int on = chome_fast_cores >= CHOME_OWN_MIN_CORES && chome_set_thread &&
                   (chome_own == 1 || (chome_own == 2 && !((stats.issued >> 8) & 1u)));
    const uint64_t core = on ? chome_core_pick(chome_cores, chome_core_count, base, place) : 0;
    if (role == chome_role_now && base == chome_base_now && core == chome_core_now &&
        (!core || chome_thread == ui_thread)) {
        return;
    }
    if (!chome_process(base & ~core) || !chome_simulation(base, core)) {
        chome_stage = "set";
        return;
    }
    if (role != chome_role_now || base != chome_base_now) {
        InterlockedIncrement(&chome_moves);
    }
    if (core != chome_core_now) {
        InterlockedIncrement(&chome_core_moves);
    }
    chome_role_now = role;
    chome_base_now = base;
    chome_core_now = core;
    chome_stage = "armed";
}

/* ---- Several X4 on one PC ---- */

static void chome_look(void) {
    const LONG me = (LONG)GetCurrentProcessId();
    LONG live[CHOME_PIDS], busy[CHOME_PIDS];
    unsigned n = 0, place = 0;
    int listed = 0;
    const LONG now_us = (LONG)InterlockedCompareExchange64(&rmid_busy_mean_us, 0, 0);
    if (now_us > 0) {
        chome_busy = chome_busy ? (7 * chome_busy + now_us) / 8 : now_us;
    }
    for (unsigned i = 0; i < CHOME_PIDS; i++) {
        const LONG pid = chome_list->pid[i];
        if (!pid) {
            continue;
        }
        if (!chome_alive(pid)) {
            InterlockedCompareExchange(&chome_list->pid[i], 0, pid);
            continue;
        }
        if (pid == me) {
            listed = 1;
            InterlockedExchange(&chome_list->busy[i], chome_busy);
        }
        busy[n] = chome_list->busy[i];
        live[n++] = pid;
    }
    for (unsigned i = 0; !listed && i < CHOME_PIDS; i++) {
        if (!InterlockedCompareExchange(&chome_list->pid[i], me, 0)) {
            listed = 1;
            InterlockedExchange(&chome_list->busy[i], chome_busy);
            busy[n] = chome_busy;
            live[n++] = me;
        }
    }
    chome_x4s = n;
    if (!listed) {
        return;
    }
    const LONG owner = chome_list->owner, now = (LONG)GetTickCount(),
               next = chome_owner(live, busy, n, owner, me, (unsigned)(now - chome_list->changed),
                                  &chome_looks);
    if (next != owner && InterlockedCompareExchange(&chome_list->owner, next, owner) == owner) {
        InterlockedExchange(&chome_list->changed, now);
    }
    for (unsigned i = 0; i < n; i++) {
        if (live[i] < me) {
            place++;
        }
    }
    const int role = chome_home.mask ? chome_role(n, chome_list->owner, me) : -1;
    chome_apply(role, role == -1 ? place : 0); /* alone on its half: the first core there */
}

/* ---- Tick, arm, restore ---- */

/* The gate tick (main thread). */
static void chome_tick(void) {
    if (!chome_armed) {
        return;
    }
    const ULONGLONG now = GetTickCount64();
    const int turned = chome_own == 2 && chome_turn != stats.issued >> 8;
    if (!turned && now - chome_polled < CHOME_POLL_MS) {
        return;
    }
    chome_polled = now;
    chome_turn = stats.issued >> 8;
    chome_look();
}
/* home: 0 off, 1 on, 2 'any'; own: 0 off, 1 on, 2 'turns'. 1 armed. */
static int chome_arm(int home, int own) {
    if (chome_armed) {
        return 1;
    }
    if (!home && !own) {
        chome_stage = "off";
        return 0;
    }
    const HMODULE k = GetModuleHandleW(L"kernel32.dll");
    const chome_info_fn info = (chome_info_fn)(void *)GetProcAddress(k, "GetSystemCpuSetInformation");
    chome_set = (chome_set_fn)(void *)GetProcAddress(k, "SetProcessDefaultCpuSets");
    chome_set_thread = (chome_set_fn)(void *)GetProcAddress(k, "SetThreadSelectedCpuSets");
    if (!info || !chome_set) {
        chome_stage = "api";
        return 0;
    }
    if (GetActiveProcessorGroupCount() != 1) {
        chome_stage = "groups";
        return 0;
    }
    DWORD_PTR process = 0, system = 0;
    if (!GetProcessAffinityMask(GetCurrentProcess(), &process, &system) || process != system) {
        chome_stage = "affinity";
        return 0;
    }
    chome_cache c[CHOME_CACHES];
    unsigned n = 0, top = 0;
    if (!chome_caches(c, &n)) {
        chome_stage = "caches";
        return 0;
    }
    static unsigned char sets[65536];
    ULONG length = 0;
    if (!info(sets, sizeof(sets), &length, GetCurrentProcess(), 0)) {
        chome_stage = "cpu_sets";
        return 0;
    }
    chome_all = 0;
    memset(chome_id, 0, sizeof(chome_id));
    for (ULONG o = 0;
         o + 20 <=
         length;) { /* SYSTEM_CPU_SET_INFORMATION: Size +0, Type +4, Id +8, Group +0xc, LogicalProcessorIndex +0xe */
        ULONG size, type, id;
        memcpy(&size, sets + o, 4);
        memcpy(&type, sets + o + 4, 4);
        memcpy(&id, sets + o + 8, 4);
        if (size < 20) {
            break;
        }
        const unsigned lp = sets[o + 14];
        if (type == 0 && lp < 64 && id) {
            chome_id[lp] = id;
            chome_all |= 1ull << lp;
        }
        o += size;
    }
    chome_home.mask = 0;
    chome_home.bytes = 0;
    chome_home_cores = chome_fast_cores = 0;
    const int best = home ? chome_pick(c, n, home == 2, &chome_next_bytes) : -1;
    if (best >= 0) {
        for (unsigned i = 0; i < chome_core_count; i++) {
            if (chome_cores[i].mask & c[best].mask) {
                ++chome_home_cores;
            }
        }
        if (chome_home_cores >= CHOME_MIN_CORES && !(c[best].mask & ~chome_all) &&
            (chome_all & ~c[best].mask)) {
            chome_home = c[best];
        }
    }
    for (unsigned i = 0; i < chome_core_count; i++) {
        if (chome_cores[i].speed > top) {
            top = chome_cores[i].speed;
        }
    }
    for (unsigned i = 0; i < chome_core_count; i++) {
        if (chome_cores[i].speed == top) {
            ++chome_fast_cores;
        }
    }
    if (!chome_home.mask && (!own || chome_fast_cores < CHOME_OWN_MIN_CORES)) {
        chome_stage = n < 2 ? "one_cache" : best < 0 ? "equal_caches" : "few_cores";
        return 0;
    }
    const HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(chome_shared),
                                        L"Local\\x4mp-cpu-home-2");
    chome_list = m ? (chome_shared *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(chome_shared))
                   : NULL; /* both live as long as this process */
    if (!chome_list) {
        if (m) {
            CloseHandle(m);
        }
        chome_stage = "list";
        return 0;
    }
    chome_own = own;
    chome_armed = 1;
    chome_stage = "armed";
    chome_polled = GetTickCount64();
    chome_look();
    return chome_role_now != -2;
}
static void chome_restore(void) {
    if (!chome_armed) {
        return;
    }
    chome_armed = 0;
    for (unsigned i = 0; i < CHOME_PIDS; i++) {
        InterlockedCompareExchange(&chome_list->pid[i], 0, (LONG)GetCurrentProcessId());
    }
    chome_simulation(chome_all, 0);
    chome_process(chome_all);
    chome_role_now = -2;
    chome_core_now = chome_base_now = 0;
    chome_stage = "restored";
}

/* ---- Status row ---- */

static int chome_status(char *out, size_t capacity) {
    const int n = snprintf(
            out, capacity,
            "armed=%d stage=%s role=%d l3_mb=%u/%u home=%llx cores=%u/%u base=%llx own=%d core=%llx x4=%u busy=%ld moves=%ld/%ld",
            chome_armed, chome_stage, chome_role_now, chome_home.bytes >> 20, chome_next_bytes >> 20,
            (unsigned long long)chome_home.mask, chome_core_count, chome_fast_cores,
            (unsigned long long)chome_base_now, chome_own, (unsigned long long)chome_core_now, chome_x4s,
            (long)chome_busy, (long)chome_moves, (long)chome_core_moves);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
