/* Nav meshes, part: gather hash; request and geometry rows (diagnostic). */

/* ---- The gather's hash ---- */

/* FNV-1a over n bytes; over x, y and z of each 16-byte vector (w is not written). */
static uint64_t nmesh_snap_bytes(uint64_t h, const unsigned char *v, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        h ^= v[i];
        h *= 0x100000001b3ull;
    }
    return h;
}
static uint64_t nmesh_snap_xyz(uint64_t h, const unsigned char *v, unsigned vectors) {
    for (unsigned k = 0; k < vectors; k++) {
        h = nmesh_snap_bytes(h, v + 16u * k, 12u); /* x, y, z; w is not written */
    }
    return h;
}
/* What the gather copied, as a hash: equal on every client unless what a build reads differs. It hashes
 * only the lanes the gather writes as floats, and a part's kind byte. Left out: process addresses, each
 * vector's w, and the stack bytes or per-process words after the floats. */
static uint64_t nmesh_snap_hash(const unsigned char *list, const unsigned char *bounds,
                                const unsigned char *obstacles) {
    uint64_t h = nmesh_snap_bytes(nmesh_snap_xyz(0xcbf29ce484222325ull, bounds, 2), bounds + 0x20, 4u),
             begin = 0, end = 0;
    memcpy(&begin, list, 8);
    memcpy(&end, list + 8, 8);
    for (uint64_t at = begin; at && end >= begin && at + X4_NAV_MESH_GATHER_PART_SIZE <= end;
         at += X4_NAV_MESH_GATHER_PART_SIZE) {
        const unsigned char *e = (const unsigned char *)(uintptr_t)at;
        h = nmesh_snap_xyz(h, e + 0x10, 4);
        h = nmesh_snap_bytes(h, e + 0x50, 1u);
        h = nmesh_snap_xyz(h, e + 0x60, 2);
        h = nmesh_snap_bytes(h, e + 0x80, 4u);
    }
    if (obstacles) {
        memcpy(&begin, obstacles, 8);
        memcpy(&end, obstacles + 8, 8);
        for (uint64_t at = begin; at && end >= begin && at + 0x70u <= end; at += 0x70u) {
            const unsigned char *o = (const unsigned char *)(uintptr_t)at;
            h = nmesh_snap_bytes(nmesh_snap_xyz(h, o, 6), o + 0x60, 4u);
        }
    }
    return h;
}

/* ---- The watch: rebuild requests and gathered geometries (diagnostic) ---- */

#define NMESH_REQ_STUB 0x400u /* on the stubs page: jmp [rip] to the request entry */
#define NMESH_BOUNDS_STUB 0x420u /* jmp [rip] to the bounds entry */
#define NMESH_REQ_RING 4096u
#define NMESH_GEOM_RING 16384u
#define NMESH_WATCH_OWNERS 512u /* components noted per gather */
#define NMESH_WATCH_PARTS 2048u /* geometries noted per gather */
#define NMESH_NAME 40u
/* The request's first two instructions (mov rax,rsp; mov [rax+0x18],rbx) go on the watch's trampoline. */
static const unsigned char nmesh_req_head[7] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x18};
#define NMESH_REQ_PIN_SIZE 0x40u
#define NMESH_REQ_PIN_SHA "062420351f4cf2bdef308e4216adc78576e5991ffaca7d87fa8b4bd7dc2e4eb7"
/* The bounds call (ff 90 c0 14 00 00): the watch's five bytes are a call to its stub, the sixth stays. */
static const unsigned char nmesh_bounds_original[6] = {0xff, 0x90, 0xc0, 0x14, 0x00, 0x00};
typedef struct {
    uint64_t tick, owner, listener_id;
    float box[4];
    uint32_t thread, scope, site, listener_class, frames[8];
} nmesh_req_row;
typedef struct {
    uint64_t take, id, owner, hash;
    uint32_t index, count, owner_class, kind, source, children, live_children;
    float pose_diff, link_diff;
    char name[NMESH_NAME];
    uint8_t gkind;
} nmesh_geom_row;
enum {
    NMESH_SRC_NONE,
    NMESH_SRC_BANK,
    NMESH_SRC_OWN
}; /* an animated part's stock pose: the published bank, the part's own +0xf0 */
/* The watch's state: the UI thread installs it. The rings' counts are interlocked: any thread writes rows. */
static int nmesh_watch_on, nmesh_req_installed, nmesh_bounds_installed;
static unsigned char nmesh_req_patched[5], nmesh_bounds_patched[5];
static nmesh_req_row *nmesh_req_ring;
static nmesh_geom_row *nmesh_geom_ring;
static volatile LONG64 nmesh_req_rows, nmesh_geom_rows;
/* Per gather (one at a time, on the thread that runs it): the owners in loop order, each with the entry count
 * before it, and per entry the animated part's notes. */
typedef struct {
    void *component;
    uint32_t start;
    float link_diff;
} nmesh_owner_note;
typedef struct {
    uint8_t source;
    float diff;
} nmesh_part_note;
static nmesh_owner_note nmesh_owners[NMESH_WATCH_OWNERS];
static unsigned nmesh_nowners;
static nmesh_part_note nmesh_parts[NMESH_WATCH_PARTS];
static const unsigned char *nmesh_watch_list; /* the gather's parts vector while it runs */
static volatile DWORD nmesh_watch_thread; /* the thread running the noted gather */
#define NMESH_WATCH_JOIN 0xffffffffu /* handed over: the join's thread takes the notes */
/* The watch's notes of the running gather. */
static uint32_t nmesh_watch_count(void) {
    const unsigned char *l = nmesh_watch_list;
    uint64_t begin = 0, end = 0;
    if (!l || !read_local(l, &begin, 8) || !read_local(l + 8, &end, 8) || end < begin) {
        return 0;
    }
    return (uint32_t)((end - begin) / X4_NAV_MESH_GATHER_PART_SIZE);
}
static int nmesh_watch_here(void) {
    return nmesh_watch_on && nmesh_watch_thread && nmesh_watch_thread == GetCurrentThreadId();
}
/* Live children of a component (its two child containers, the walk X4's attention pass makes), for the
 * watch's comparison with the cached list. -1 unreadable. */
static int nmesh_live_children(const unsigned char *component) {
    int n = 0;
    for (unsigned b = 0; b < 2; b++) {
        unsigned char *blocks = NULL;
        if (!read_local(component + (b ? 0xa8 : 0xa0), &blocks, 8)) {
            return -1;
        }
        if (!blocks) {
            continue;
        }
        uint64_t first = 0, last = 0;
        uint32_t count = 0;
        if (!read_local(blocks + 0x20, &count, 4)) {
            return -1;
        }
        if (!count) {
            continue;
        }
        if (!read_local(blocks + 8, &first, 8) || !read_local(blocks + 0x10, &last, 8) || last < first ||
            last - first > 0x100000) {
            return -1;
        }
        for (uint64_t at = first; at < last; at += 0x20) {
            uint64_t vb = 0, ve = 0;
            if (!read_local((const void *)(uintptr_t)at, &vb, 8) ||
                !read_local((const void *)(uintptr_t)(at + 8), &ve, 8) || ve < vb || ve - vb > 0x100000) {
                return -1;
            }
            for (uint64_t e = vb; e < ve; e += 8) {
                uint64_t c = 0;
                if (read_local((const void *)(uintptr_t)e, &c, 8) && c) {
                    ++n;
                }
            }
        }
    }
    return n;
}
/* The watch's bounds hook (site 0x1088bf6, through its stub): the gather's loop takes its next component. */
static void nmesh_bounds_note(void *component) {
    if (!nmesh_watch_here() || nmesh_nowners >= NMESH_WATCH_OWNERS) {
        return;
    }
    nmesh_owners[nmesh_nowners].component = component;
    nmesh_owners[nmesh_nowners].start = nmesh_watch_count();
    nmesh_owners[nmesh_nowners].link_diff = -2.0f; /* no link (the object itself, or over 500 m) */
    ++nmesh_nowners;
}
/* After a noted gather: a NAV_MESH_GEOM_ROW per geometry (its owner by the bounds notes, kind, name,
 * transform hash and the part notes). */
static void nmesh_watch_rows(const unsigned char *list) {
    uint64_t begin = 0, end = 0;
    if (!nmesh_geom_ring || !list || !read_local(list, &begin, 8) || !read_local(list + 8, &end, 8) ||
        end < begin) {
        return;
    }
    const uint32_t count = (uint32_t)((end - begin) / X4_NAV_MESH_GATHER_PART_SIZE);
    unsigned owner = 0;
    for (uint32_t i = 0; i < count; i++) {
        const unsigned char *e = (const unsigned char *)(uintptr_t)(begin + X4_NAV_MESH_GATHER_PART_SIZE * i);
        while (owner + 1 < nmesh_nowners && nmesh_owners[owner + 1].start <= i) {
            ++owner;
        }
        nmesh_geom_row r;
        memset(&r, 0, sizeof(r));
        r.take = nmesh_b.take;
        r.id = nmesh_b.id;
        r.gkind = (uint8_t)nmesh_b.kind;
        r.index = i;
        r.count = count;
        r.source = NMESH_SRC_NONE;
        r.pose_diff = -1.0f;
        r.link_diff = -2.0f;
        if (owner < nmesh_nowners) {
            const unsigned char *c = nmesh_owners[owner].component;
            uintptr_t vt = 0;
            if (c) {
                read_local(c + 8, &r.owner, 8);
                if (read_local(c, &vt, 8) && vt >= (uintptr_t)image &&
                    vt < (uintptr_t)X4P(X4_RVA_IMAGE_END)) {
                    r.owner_class = (uint32_t)(X4R(vt));
                }
            }
            r.link_diff = nmesh_owners[owner].link_diff;
            if (c) {
                unsigned idx = 0;
                read_local(X4P(X4_RVA_COMPONENT_VIEW_CACHE_INDEX), &idx,
                           4); /* g_ComponentViewCacheIndex: the bank the gather walked */
                uint64_t cb = 0, ce = 0;
                if (idx < 2 &&
                    read_local(c + X4_OFF_COMPONENT_VIEW_CHILDREN + idx * X4_OFF_COMPONENT_VIEW_CACHE_STRIDE,
                               &cb, 8) &&
                    read_local(c + X4_OFF_COMPONENT_CACHED_CHILDREN_END +
                                       idx * X4_OFF_COMPONENT_VIEW_CACHE_STRIDE,
                               &ce, 8) &&
                    ce >= cb) {
                    r.children = (uint32_t)((ce - cb) / 8u);
                }
                const int live = nmesh_live_children(c);
                r.live_children = live < 0 ? 0xffffffffu : (uint32_t)live;
            }
        }
        if (i < NMESH_WATCH_PARTS && nmesh_parts[i].source) {
            r.source = nmesh_parts[i].source;
            r.pose_diff = nmesh_parts[i].diff;
        }
        uint8_t k = 0;
        read_local(e + 0x50, &k, 1);
        r.kind = k;
        uint64_t h = 0xcbf29ce484222325ull;
        unsigned char m[0x40];
        if (read_local(e + 0x10, m, 0x40)) {
            for (unsigned row = 0; row < 4; row++) {
                h = nmesh_snap_bytes(h, m + 16u * row, 12u);
            }
        }
        r.hash = h;
        const unsigned char *geometry = NULL;
        if (read_local(e, &geometry, 8) && geometry) {
            uint64_t size = 0, cap = 0;
            const unsigned char *text = geometry + X4_OFF_GEOMETRY_NAME;
            if (x4_geometry_read_name_size_at(geometry, &size, 8) &&
                x4_geometry_read_name_capacity_at(geometry, &cap, 8)) {
                if (cap > X4_STD_STRING_INLINE_CAPACITY) {
                    x4_geometry_read_name_at(geometry, &text, 8);
                }
                size_t n = size < NMESH_NAME - 1 ? (size_t)size : NMESH_NAME - 1;
                if (n && read_local(text, r.name, n)) {
                    r.name[n] = 0;
                } else {
                    r.name[0] = 0;
                }
                for (size_t j = 0; j < n; j++) {
                    if (r.name[j] <= ' ' || r.name[j] > '~') {
                        r.name[j] = '_';
                    }
                }
            }
        }
        LONG64 at = InterlockedIncrement64(&nmesh_geom_rows) - 1;
        nmesh_geom_ring[(uint64_t)at % NMESH_GEOM_RING] = r;
    }
}
static void nmesh_req_hook(void *owner, void *box, void *rsi, void *r15);
__attribute__((used)) static void (*nmesh_req_hook_ptr)(void *, void *, void *, void *) = nmesh_req_hook;
/* X4's request after the two instructions on the trampoline. */
__attribute__((used)) static void *nmesh_req_resume;
__attribute__((used)) static void (*nmesh_bounds_note_ptr)(void *) = nmesh_bounds_note;
/* Entered as X4's request (its entry jumps here through the stubs page). The caller's rsi and r15, where the
 * listener sites keep their listener, become the third and fourth argument. Then a plain jump: the hook's
 * caller is X4's, and a stack walk from it sees X4's frames only. */
__attribute__((naked)) static void nmesh_req_entry(void) {
    __asm__ volatile("movq %rsi, %r8\n\tmovq %r15, %r9\n\tjmpq *nmesh_req_hook_ptr(%rip)\n\t");
}
/* X4's first two instructions of the request (no RIP-relative operand), then on into X4's request. */
__attribute__((naked)) static void nmesh_req_trampoline(void) {
    __asm__ volatile(".byte 0x48,0x8b,0xc4,0x48,0x89,0x58,0x18\n\tjmpq *nmesh_req_resume(%rip)\n\t");
}
/* The gather's bounds call: five of X4's six bytes call here, and the sixth is skipped on the way back. It
 * notes the component, then makes X4's own call [rax+0x14c0] with every argument register as it was. Entered
 * as X4 calls (rsp 8 mod 16). */
__attribute__((naked)) static void nmesh_bounds_entry(void) {
    __asm__ volatile("incq (%rsp)\n\t"
                     "pushq %rcx\n\tpushq %rdx\n\tpushq %r8\n\tpushq %r9\n\tsubq $0x28, %rsp\n\t"
                     "callq *nmesh_bounds_note_ptr(%rip)\n\t"
                     "addq $0x28, %rsp\n\tpopq %r9\n\tpopq %r8\n\tpopq %rdx\n\tpopq %rcx\n\t"
                     "movq (%rcx), %rax\n\tjmpq *0x14c0(%rax)\n\t");
}
/* The six calls of the request (X4 9.00) by their return address, and where the caller keeps its listener
 * (1 rsi, 2 r15, 0 none). The listener's component is the runtime ID at its +0x18. */
static const struct {
    uint32_t back;
    uint8_t reg;
} nmesh_req_sites[] = {
        {0x116e7e6u,
         1}, /* DockingBayFenceStateListener slot 569 0x116e660 (call 0x116e7e1): the listener in rsi, its component in rbx */
        {0x116e278u, 2}, /* CockpitStateListener slot 569 0x116e230 (call 0x116e273): the listener in r15 */
        {0x116e4aeu, 2}, /* its second request (call 0x116e4a9), a dock area or build module */
        {0x116e0e6u,
         2}, /* ActivationStateListener slot 569 0x116dc00 (call 0x116e0e1): the listener in r15 */
        {0x544eb3u, 0}, /* the docking bay's platform update 0x544cc0 (call 0x544eae) */
        {0xc9664au, 0}}; /* CreatePropAction 0xc961e0 (call 0xc96645) */
/* An address in X4's image as its RVA, else 0. */
static uint32_t nmesh_image_rva(const void *p) {
    const uintptr_t v = (uintptr_t)p;
    return image && v >= (uintptr_t)image && v < (uintptr_t)X4P(X4_RVA_IMAGE_END) ? (uint32_t)(X4R(v)) : 0;
}
/* Every rebuild request (any thread): a NAV_MESH_REQ_ROW, then X4's request through the trampoline. */
static void nmesh_req_hook(void *owner, void *box, void *rsi, void *r15) {
    if (nmesh_req_ring) {
        nmesh_req_row r;
        memset(&r, 0, sizeof(r));
        r.tick = *(volatile uint64_t *)&stats.issued;
        const DWORD me = GetCurrentThreadId();
        r.thread = me == ui_thread ? 1u : me == nmesh_join_thread ? 2u : 0u;
        void *frames[24];
        const USHORT got = unwind_capture(0, 24, frames, NULL);
        unsigned k = 0;
        for (USHORT i = 0; i < got && k < 8; i++) {
            const uint32_t f = nmesh_image_rva(frames[i]);
            if (f) {
                r.frames[k++] = f;
            }
        }
        r.site = r.frames[0];
        r.scope = me == ui_thread ? view_ui_scope() : VIEW_UI_NONE;
        if (r.scope == VIEW_UI_NONE && animl_under_cache(frames, got)) {
            r.scope = VIEW_UI_SCOPES; /* a cache build on the stack */
        }
        if (owner) {
            read_local((unsigned char *)owner + 8, &r.owner, 8);
        }
        if (box) {
            float e[4], c[4];
            if (read_local(box, e, 16) && read_local((unsigned char *)box + 16, c, 16)) {
                r.box[0] = c[0];
                r.box[1] = c[2];
                r.box[2] = e[0];
                r.box[3] = e[2];
            }
        }
        for (unsigned i = 0; i < sizeof(nmesh_req_sites) / sizeof(*nmesh_req_sites); i++) {
            if (nmesh_req_sites[i].back != r.site || !nmesh_req_sites[i].reg) {
                continue;
            }
            const unsigned char *listener = nmesh_req_sites[i].reg == 1 ? rsi : r15;
            uintptr_t vt = 0;
            if (listener && read_local(listener, &vt, 8)) {
                r.listener_class = nmesh_image_rva((const void *)vt);
                read_local(listener + 0x18, &r.listener_id, 8);
            }
        }
        const LONG64 at = InterlockedIncrement64(&nmesh_req_rows) - 1;
        nmesh_req_ring[(uint64_t)at % NMESH_REQ_RING] = r;
    }
    ((nmesh_request_fn)(void *)nmesh_req_trampoline)(owner, box);
}
/* A rel32 from from_next reaches to, with room to spare. */
static int nmesh_rel_fits(const void *from_next, const void *to) {
    const intptr_t d = (intptr_t)to - (intptr_t)from_next;
    return d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000;
}
/* The watch's two patches back to X4's bytes (at the stop, or a failed arming). */
static void nmesh_watch_uninstall(void) {
    if (nmesh_req_installed && view_cas_bytes(NMESH_REQUEST, nmesh_req_patched, nmesh_req_head, 5)) {
        nmesh_req_installed = 0;
    }
    if (nmesh_bounds_installed &&
        view_cas_bytes(NMESH_BOUNDS_SITE, nmesh_bounds_patched, nmesh_bounds_original, 5)) {
        nmesh_bounds_installed = 0;
    }
    if (!nmesh_req_installed && !nmesh_bounds_installed) {
        nmesh_watch_on = 0;
    }
}
/* gate.nav_mesh_watch(): after the arming (the stubs page), before the first admitted frame. 1 armed. */
static int nmesh_watch_arm(void) {
    if (nmesh_watch_on) {
        return 1;
    }
    if (!nmesh_installed || !nmesh_stubs || stats.issued) {
        nmesh_stage = "watch_state";
        return 0;
    }
    if (!nmesh_req_ring) {
        nmesh_req_ring = calloc(NMESH_REQ_RING, sizeof(*nmesh_req_ring));
    }
    if (!nmesh_geom_ring) {
        nmesh_geom_ring = calloc(NMESH_GEOM_RING, sizeof(*nmesh_geom_ring));
    }
    if (!nmesh_req_ring || !nmesh_geom_ring) {
        nmesh_stage = "watch_memory";
        return 0;
    }
    if (memcmp(X4P(NMESH_REQUEST), nmesh_req_head, sizeof(nmesh_req_head)) ||
        !hash_ok(X4P(NMESH_REQUEST), NMESH_REQ_PIN_SIZE, NMESH_REQ_PIN_SHA) ||
        memcmp(X4P(NMESH_BOUNDS_SITE), nmesh_bounds_original, sizeof(nmesh_bounds_original))) {
        nmesh_stage = "watch_pins";
        return 0;
    }
    if (!nmesh_rel_fits(X4P(NMESH_REQUEST) + 5, nmesh_stubs + NMESH_REQ_STUB) ||
        !nmesh_rel_fits(X4P(NMESH_BOUNDS_SITE) + 5, nmesh_stubs + NMESH_BOUNDS_STUB)) {
        nmesh_stage = "watch_reach";
        return 0;
    }
    /* executable throughout: the sites' stubs on this page are live */
    DWORD old, ignored;
    if (!VirtualProtect(nmesh_stubs, NMESH_STUB_SIZE, PAGE_EXECUTE_READWRITE, &old)) {
        nmesh_stage = "watch_stubs";
        return 0;
    }
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *t = (void *)nmesh_req_entry;
    memcpy(nmesh_stubs + NMESH_REQ_STUB, jump, 6);
    memcpy(nmesh_stubs + NMESH_REQ_STUB + 6, &t, 8);
    t = (void *)nmesh_bounds_entry;
    memcpy(nmesh_stubs + NMESH_BOUNDS_STUB, jump, 6);
    memcpy(nmesh_stubs + NMESH_BOUNDS_STUB + 6, &t, 8);
    if (!VirtualProtect(nmesh_stubs, NMESH_STUB_SIZE, PAGE_EXECUTE_READ, &ignored)) {
        nmesh_stage = "watch_stubs";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), nmesh_stubs, NMESH_STUB_SIZE);
    nmesh_req_resume = X4P(NMESH_REQUEST) + sizeof(nmesh_req_head);
    int32_t rel = (int32_t)((intptr_t)(nmesh_stubs + NMESH_REQ_STUB) - (intptr_t)(X4P(NMESH_REQUEST) + 5));
    nmesh_req_patched[0] = 0xe9;
    memcpy(nmesh_req_patched + 1, &rel, 4);
    rel = (int32_t)((intptr_t)(nmesh_stubs + NMESH_BOUNDS_STUB) - (intptr_t)(X4P(NMESH_BOUNDS_SITE) + 5));
    nmesh_bounds_patched[0] = 0xe8;
    memcpy(nmesh_bounds_patched + 1, &rel, 4);
    nmesh_watch_on = 1;
    if (view_cas_bytes(NMESH_BOUNDS_SITE, nmesh_bounds_original, nmesh_bounds_patched, 5)) {
        nmesh_bounds_installed = 1;
    }
    if (nmesh_bounds_installed && view_cas_bytes(NMESH_REQUEST, nmesh_req_head, nmesh_req_patched, 5)) {
        nmesh_req_installed = 1;
    }
    if (!nmesh_req_installed) {
        nmesh_watch_uninstall();
        nmesh_watch_on = 0;
        nmesh_stage = "watch_cas";
        return 0;
    }
    return 1;
}
/* The watch's two patches are still ours (or the watch is off). */
static int nmesh_watch_owned(void) {
    if (!nmesh_watch_on) {
        return 1;
    }
    unsigned char a[5], b[5];
    return read_local(X4P(NMESH_REQUEST), a, 5) && !memcmp(a, nmesh_req_patched, 5) &&
           read_local(X4P(NMESH_BOUNDS_SITE), b, 5) && !memcmp(b, nmesh_bounds_patched, 5);
}
/* NAV_MESH_REQ_ROW and NAV_MESH_GEOM_ROW by index (the keys are resolved here); evicted=1 once gone. */
static int nmesh_req_row_text(uint64_t index, char *out, size_t cap) {
    const LONG64 count = InterlockedCompareExchange64(&nmesh_req_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!nmesh_req_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)NMESH_REQ_RING && index < (uint64_t)(count - (LONG64)NMESH_REQ_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const nmesh_req_row r = nmesh_req_ring[index % NMESH_REQ_RING];
    unsigned klass = WORLD_KEY_NONE, lklass = WORLD_KEY_NONE;
    const uint64_t key = r.owner ? world_identity_key(r.owner, &klass) : 0,
                   lkey = r.listener_id ? world_identity_key(r.listener_id, &lklass) : 0;
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r.tick);
    status_uint(&row, "thread", r.thread);
    status_uint(&row, "scope", r.scope);
    status_hex64(&row, "key", key);
    status_uint(&row, "klass", klass);
    status_key(&row, "box");
    status_append_fixed(&row, r.box[0], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, r.box[1], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, r.box[2], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, r.box[3], 3);
    status_hex(&row, "site", r.site);
    status_hex(&row, "listener", r.listener_class);
    status_hex64(&row, "lkey", lkey);
    status_uint(&row, "lklass", lklass);
    status_key(&row, "frames");
    status_append_hex(&row, r.frames[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[1]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[2]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[3]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[4]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[5]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[6]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[7]);
    return status_end(&row);
}
static int nmesh_geom_row_text(uint64_t index, char *out, size_t cap) {
    const LONG64 count = InterlockedCompareExchange64(&nmesh_geom_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!nmesh_geom_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)NMESH_GEOM_RING && index < (uint64_t)(count - (LONG64)NMESH_GEOM_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const nmesh_geom_row r = nmesh_geom_ring[index % NMESH_GEOM_RING];
    unsigned klass = WORLD_KEY_NONE, oklass = WORLD_KEY_NONE;
    const uint64_t key = world_identity_key(r.id, &klass),
                   okey = r.owner ? world_identity_key(r.owner, &oklass) : 0;
    static const char *sources[] = {"-", "bank", "own"};
    char name[NMESH_NAME];
    memcpy(name, r.name, NMESH_NAME);
    name[NMESH_NAME - 1] = 0;
    status_u64(&row, "index", index);
    status_u64(&row, "take", r.take);
    status_text(&row, "kind", r.gkind == NMESH_K_GENERATE ? "generate" : "regenerate");
    status_hex64(&row, "key", key);
    status_uint(&row, "klass", klass);
    status_key(&row, "i");
    status_append_uint(&row, r.index);
    status_append_text(&row, "/");
    status_append_uint(&row, r.count);
    status_uint(&row, "gkind", r.kind);
    status_hex64(&row, "owner", okey);
    status_uint(&row, "oklass", oklass);
    status_hex(&row, "oclass", r.owner_class);
    status_uint(&row, "children", r.children);
    status_int(&row, "live", r.live_children == 0xffffffffu ? -1 : (int)r.live_children);
    status_text(&row, "src", sources[r.source < 3 ? r.source : 0]);
    status_fixed(&row, "pose_diff", r.pose_diff, 5);
    status_fixed(&row, "link_diff", r.link_diff, 5);
    status_hex64(&row, "hash", r.hash);
    status_text(&row, "name", name[0] ? name : "-");
    return status_end(&row);
}
