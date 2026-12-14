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
#define NMESH_C_BOUNDS_ENTRY
#include "determinism/navigation/nav_mesh/c_kept_request.h"
#undef NMESH_C_BOUNDS_ENTRY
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
