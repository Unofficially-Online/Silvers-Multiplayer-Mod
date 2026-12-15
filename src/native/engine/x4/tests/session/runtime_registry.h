/* In-memory model of the runtime ID bank, free list and object generations for lockstep tests. */
static unsigned char *test_rid_map(void) {
    unsigned char *p;
    memcpy(&p, X4P(RID_MAP), sizeof(p));
    return p;
}
static void test_rid_select(unsigned char *p) {
    memcpy(X4P(RID_MAP), &p, sizeof(p));
}
typedef struct {
    unsigned char *map;
    unsigned blocks;
} test_rid_process;
static uint64_t *test_rid_entry(unsigned char *map, uint32_t slot) {
    return (uint64_t *)rid_slot(map, slot);
}
static void test_rid_append_block(unsigned char *map, unsigned block) {
    /* EnsureFreeSlots: a new block's slots, in order, at the tail. */
    unsigned char *base = VirtualAlloc(NULL, 0xaaaac0, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(base);
    memcpy(map + 0x58 + block * 8u, &base, 8);
    const uint32_t first = block * 0x100000u + 1u, last = block * 0x100000u + 0x100000u;
    uint32_t tail = *(uint32_t *)(map + 0x54);
    if (tail) {
        uint64_t *t = test_rid_entry(map, tail);
        *t = (*t & 0xffffffffULL) | ((uint64_t)first << 32);
    } else {
        *(uint32_t *)(map + 0x50) = first;
    }
    for (uint32_t slot = first; slot <= last; slot++) {
        *test_rid_entry(map, slot) = (slot == first ? (uint64_t)tail : (uint64_t)(slot - 1u)) |
                                     (slot < last ? (uint64_t)(slot + 1u) << 32 : 0u);
    }
    *(uint32_t *)(map + 0x54) = last;
    *(uint32_t *)(map + 0x44) += 0x100000u;
}
static test_rid_process test_rid_new(void) {
    test_rid_process p;
    p.map = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(p.map);
    p.blocks = 1;
    InitializeCriticalSection((CRITICAL_SECTION *)(p.map + 0x10));
    test_rid_append_block(p.map, 0);
    return p;
}
static void test_rid_free_process(test_rid_process *p) {
    for (unsigned b = 0; b < 32u; b++) {
        void *base;
        memcpy(&base, p->map + 0x58 + b * 8u, 8);
        if (base) {
            assert(VirtualFree(base, 0, MEM_RELEASE));
        }
    }
    DeleteCriticalSection((CRITICAL_SECTION *)(p->map + 0x10));
    assert(VirtualFree(p->map, 0, MEM_RELEASE));
}
/* AssignNewID: EnsureFreeSlots, then the head through InsertAtSlot. */
static uint64_t test_rid_insert(test_rid_process *p) {
    unsigned char *map = p->map;
    if (*(uint32_t *)(map + 0x44) < RID_FREE_MIN) {
        test_rid_append_block(map, p->blocks++);
    }
    const uint32_t slot = *(uint32_t *)(map + 0x50);
    assert(slot);
    uint64_t *e = test_rid_entry(map, slot);
    const uint32_t prev = (uint32_t)*e, next = (uint32_t)(*e >> 32);
    if (!prev) {
        *(uint32_t *)(map + 0x50) = next;
    } else {
        uint64_t *q = test_rid_entry(map, prev);
        *q = (*q & 0xffffffffULL) | ((uint64_t)next << 32);
    }
    if (!next) {
        *(uint32_t *)(map + 0x54) = prev;
    } else {
        uint64_t *q = test_rid_entry(map, next);
        *q = (*q & 0xffffffff00000000ULL) | prev;
    }
    unsigned entry;
    unsigned char *b = rid_bucket(map, slot, &entry);
    *e = (uint64_t)(uintptr_t)map;
    *(uint32_t *)(b + 0x1c) |= 1u << (entry * 4u + 16u);
    *(uint32_t *)(map + 0x40) += 1u;
    *(uint32_t *)(map + 0x44) -= 1u;
    *(uint64_t *)(map + 0x38) += 1u;
    return ((uint64_t)rid_slot_generation(map, slot) << 25) | slot;
}
/* Remove as native: generation, unused, appended at the tail. */
static uint64_t test_rid_remove_native(void *mapv, uint64_t id) {
    unsigned char *map = mapv;
    const uint32_t slot = (uint32_t)id & 0x1ffffffu;
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(map + 0x10);
    EnterCriticalSection(lock);
    unsigned entry;
    unsigned char *b = rid_bucket(map, slot, &entry);
    uint64_t ok = 0;
    if (b && ((*(uint32_t *)(b + 0x1c) >> (entry * 4u + 16u)) & 1u) &&
        rid_slot_generation(map, slot) == ((uint32_t)(id >> 25) & 0xffffu)) {
        *(uint32_t *)(b + 0x1c) &= ~(0xfu << (entry * 4u + 16u));
        uint32_t *g = (uint32_t *)(b + 0x18 + (entry >> 1) * 4u);
        const unsigned shift = (entry & 1u) * 16u;
        const uint32_t next = (((*g >> shift) & 0xffffu) + 1u) & 0xffffu;
        *g = (*g & ~(0xffffu << shift)) | (next << shift);
        const uint32_t tail = *(uint32_t *)(map + 0x54);
        *test_rid_entry(map, slot) = tail;
        if (!tail) {
            *(uint32_t *)(map + 0x50) = slot;
        } else {
            uint64_t *q = test_rid_entry(map, tail);
            *q = (*q & 0xffffffffULL) | ((uint64_t)slot << 32);
        }
        *(uint32_t *)(map + 0x54) = slot;
        *(uint32_t *)(map + 0x40) -= 1u;
        *(uint32_t *)(map + 0x44) += 1u;
        ok = 1;
    }
    LeaveCriticalSection(lock);
    return ok;
}
static uint64_t test_rid_stub_result;
static uint64_t test_rid_remove_stub(void *map, uint64_t id) {
    (void)map;
    (void)id;
    return test_rid_stub_result;
}
/* The pre-load history: live objects stay (their IDs returned), the rest are freed. */
static unsigned test_rid_preload(test_rid_process *p, uint64_t *live, unsigned stay, unsigned transient) {
    for (unsigned i = 0; i < transient; i++) {
        assert(test_rid_remove_native(p->map, test_rid_insert(p)));
    }
    for (unsigned i = 0; i < stay; i++) {
        live[i] = test_rid_insert(p);
    }
    return stay;
}
/* Cross the first bank boundary during the load, freeing transient objects along the way. */
static uint64_t test_rid_load(test_rid_process *p, const uint64_t *old, unsigned olds, uint32_t count,
                              uint64_t *keep, unsigned keeps) {
    uint64_t digest = 0;
    static uint64_t ring[64];
    memset(ring, 0, sizeof(ring));
    for (uint32_t i = 0; i < count; i++) {
        if (i == 100) {
            for (unsigned k = 0; k < olds; k++) {
                rid_remove(p->map, old[k]);
            }
        }
        uint64_t id = test_rid_insert(p);
        digest = lockstep_mix(digest ^ id);
        if (i < keeps) {
            keep[i] = id;
        }
        if (i % 3 == 0) { /* a transient: freed a little later */
            uint64_t *r = &ring[i % 64];
            if (*r) {
                assert(rid_remove(p->map, *r) & 1u);
            }
            *r = id;
        }
    }
    return digest;
}
