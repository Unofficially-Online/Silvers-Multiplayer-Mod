/* Hybrid sectors, part: the member table and the movers' poses. */

/* ---- Members ---- */

static void *hyb_lookup(uint64_t runtime) {
    void *map = NULL;
    uint64_t id = 0;
    if (!runtime || !read_local(X4P(HYB_MAP), &map, 8) || !map) {
        return NULL;
    }
    hyb_find_fn find = hyb_find_override ? hyb_find_override : (hyb_find_fn)(void *)(X4P(HYB_FIND));
    unsigned char *object = find(map, runtime, 4);
    return object && read_local(object + 8, &id, 8) && id == runtime ? object : NULL;
}
static uint32_t hyb_parent_tag(const unsigned char *object) {
    unsigned char *parent = NULL;
    uint64_t id = 0, key;
    if (!x4_component_read_parent_at(object, &parent, 8) || !parent || !read_local(parent + 8, &id, 8) ||
        !(key = world_identity_portable(id))) {
        return 0;
    }
    return (uint32_t)lockstep_mix(key);
}
/* Positional (class 77) as the census decides it (world_class_flags: the verified IsRealClass bitmap): only
 * those have the movement controller at +0x200 the census reads. */
static int (*hyb_positional_override)(const unsigned char *object); /* tests; NULL: the class bitmap */
static int hyb_positional(const unsigned char *object) {
    if (hyb_positional_override) {
        return hyb_positional_override(object);
    }
    uintptr_t vtable = 0;
    if (!read_local(object, &vtable, 8)) {
        return 0;
    }
    const unsigned flags = world_class_flags(vtable);
    return !(flags & 0x80000000u) && (flags & 2u);
}
/* A mover's pose as the census reads its motion: the NavigationController's current pathing slot (position,
 * the three axis rows, linear velocity) or a getter form's four vectors (position, axis rows). */
static int hyb_read_pose(unsigned char *object, hyb_pose *out) {
    unsigned char *controller = NULL;
    uintptr_t vtable = 0;
    float f[24];
    memset(out, 0, sizeof(*out));
    if (!hyb_positional(object)) {
        return 0;
    }
    if (!x4_positional_read_movement_controller_at(object, &controller, 8) || !controller ||
        !read_local(controller, &vtable, 8)) {
        return 0;
    }
    vtable = pslot_canonical_vtable(vtable);
    if (vtable < (uintptr_t)image || vtable >= (uintptr_t)(X4P(X4_RVA_IMAGE_END))) {
        return 0;
    }
    if (X4R(vtable) == HYB_NAV_KIND) {
        unsigned char *slots = NULL;
        uint32_t index = 0;
        if (!read_local(controller + 0x30, &slots, 8) || !slots || !read_local(X4P(HYB_BANK), &index, 4) ||
            index > 1 || !read_local(slots + index * 0x1a0u, f, 0x60)) {
            return 0;
        }
        out->velocity = 1;
    } else {
        uintptr_t getter = 0;
        unsigned char *at = NULL;
        if (!read_local((void *)(vtable + 0x30), &getter, 8)) {
            return 0;
        }
        if (getter == (uintptr_t)(X4P(HYB_GETTER_A))) {
            at = controller + 0x10;
        } else if (getter == (uintptr_t)(X4P(HYB_GETTER_B))) {
            at = controller + 0x20;
        }
        if (!at || !read_local(at, f, 0x40)) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        out->p[i] = f[i];
        out->r[i] = f[4 + i];
        out->r[3 + i] = f[8 + i];
        out->r[6 + i] = f[12 + i];
        out->v[i] = out->velocity ? f[16 + i] : 0.0;
    }
    for (unsigned i = 0; i < 3; i++) {
        if (!isfinite(out->p[i]) || !isfinite(out->v[i])) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 9; i++) {
        if (!isfinite(out->r[i])) {
            return 0;
        }
    }
    out->parent = hyb_parent_tag(object);
    return 1;
}
static int hyb_member_compare(const void *a, const void *b) {
    uint64_t x = ((const hyb_member *)a)->key, y = ((const hyb_member *)b)->key;
    return x < y ? -1 : x > y;
}
static hyb_member *hyb_member_find(uint64_t key) {
    unsigned lo = 0, hi = hyb_member_count;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (hyb_members[mid].key < key) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < hyb_member_count && hyb_members[lo].key == key ? &hyb_members[lo] : NULL;
}
static int hyb_member_add(uint64_t key, uint64_t runtime, unsigned char *object, unsigned sector) {
    if (hyb_next_count >= HYB_MEMBERS) {
        ++hyb_member_overflow;
        return 0;
    }
    hyb_pose pose;
    hyb_member *m = &hyb_next[hyb_next_count++];
    memset(m, 0, sizeof(*m));
    m->key = key;
    m->runtime = runtime;
    m->object = object;
    m->sector = (unsigned char)sector;
    m->mover = (unsigned char)hyb_read_pose(object, &pose);
    return 1;
}
/* hyb_next becomes the member table; entered/left against the old one, published poses carried over. */
static void hyb_members_swap(int count_changes) {
    qsort(hyb_next, hyb_next_count, sizeof(*hyb_next), hyb_member_compare);
    unsigned i = 0, j = 0;
    while (i < hyb_member_count || j < hyb_next_count) {
        if (j >= hyb_next_count || (i < hyb_member_count && hyb_members[i].key < hyb_next[j].key)) {
            if (count_changes && !hyb_members[i].gone) {
                ++hyb_left;
            }
            ++i;
        } else if (i >= hyb_member_count || hyb_next[j].key < hyb_members[i].key) {
            if (count_changes) {
                ++hyb_entered;
            }
            ++j;
        } else {
            hyb_member *n = &hyb_next[j];
            const hyb_member *o = &hyb_members[i];
            n->proxied = o->proxied;
            n->published = o->published;
            n->parent = o->parent;
            memcpy(n->position, o->position, sizeof(n->position));
            ++i;
            ++j;
        }
    }
    hyb_member *t = hyb_members;
    hyb_members = hyb_next;
    hyb_next = t;
    hyb_member_count = hyb_next_count;
    hyb_next_count = 0;
    ++hyb_rebuilds;
}
/* The first hybrid frame: every identity below an owned sector. */
static int hyb_scan(void) {
    hyb_next_count = 0;
    if (world_identities) {
        for (unsigned i = 0; i < WORLD_IDENTITY_CAPACITY; i++) {
            const world_identity_entry *e = &world_identities[i];
            if (!e->runtime) {
                continue;
            }
            unsigned char *object = hyb_lookup(e->runtime);
            const unsigned in = object ? hyb_inside(object) : 0;
            if (in && !hyb_member_add(e->saved, e->runtime, object, in - 1)) {
                return hyb_fail("members_full");
            }
        }
    }
    if (created_enabled() && created_live) {
        int ok = 1;
        AcquireSRWLockShared(&created_lock);
        for (unsigned i = 0; ok && i < created_live_count; i++) {
            unsigned char *object = hyb_lookup(created_live[i].runtime);
            const unsigned in = object ? hyb_inside(object) : 0;
            if (in) {
                ok = hyb_member_add(created_live[i].created, created_live[i].runtime, object, in - 1);
            }
        }
        ReleaseSRWLockShared(&created_lock);
        if (!ok) {
            return hyb_fail("members_full");
        }
    }
    hyb_members_swap(0);
    return 1;
}
