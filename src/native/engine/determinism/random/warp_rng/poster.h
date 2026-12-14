/* Warp RNG, part: who posted a warp (the constructor hook and its table), and the per-tick ordinals. */

static unsigned wr_poster_slot(const void *event) {
    return (unsigned)(lockstep_mix((uint64_t)(uintptr_t)event) & (WR_POSTERS - 1));
}
#ifndef WR_OWN_PLATFORM
/* Any thread: the constructor ran; ret is its caller's return address. */
static void *wr_construct_run(wr_ctor_fn original, uintptr_t ret, void *event, void *space, void *transform,
                              void *record, unsigned char a, unsigned char b) {
    void *result = original(event, space, transform, record, a, b);
    if (event && InterlockedCompareExchange(&wr_active, 0, 0)) {
        wr_poster_t p = {(uintptr_t)event, stats.issued,
                         ret >= (uintptr_t)image && X4R(ret) < 0x6fa9000u ? (uint32_t)(X4R(ret))
                                                                          : 0xffffffffu,
                         (uint8_t)path_thread_class()};
        unsigned slot = wr_poster_slot(event);
        AcquireSRWLockExclusive(&wr_poster_lock);
        wr_posters[slot] = p;
        ReleaseSRWLockExclusive(&wr_poster_lock);
        InterlockedIncrement64(&wr_constructed);
        if (p.site == WR_FRAME_SITE) {
            wr_frame_note(event, (const unsigned char *)transform);
        }
    }
    return result;
}
/* noinline: the return address is the native caller's (entered by jmp from the thunk and wr_construct). */
static __attribute__((noinline, used)) void *wr_construct_c(void *event, void *space, void *transform,
                                                            void *record, unsigned char a, unsigned char b) {
    return wr_construct_run(wr_ctor_override ? wr_ctor_override : (wr_ctor_fn)(thunk + WR_CTOR_THUNK),
                            (uintptr_t)__builtin_return_address(0), event, space, transform, record, a, b);
}
/* The thunk's target: the caller's two registers that hold the gate poster's ship and gate go to wr_regs,
 * then a jump to the C body, so its return address stays the native caller's. */
__attribute__((naked)) static void *wr_construct(void *event, void *space, void *transform, void *record,
                                                 unsigned char a, unsigned char b) {
    __asm__("movq %rdi, wr_regs(%rip)\n\tmovq %r12, wr_regs+8(%rip)\n\tjmp wr_construct_c");
}
#endif

/* The dispatch takes its event's note (an inline-constructed event finds none or another address's). */
static wr_poster_t wr_take_poster(const void *event) {
    wr_poster_t p;
    memset(&p, 0, sizeof(p));
    if (!event) {
        return p;
    }
    unsigned slot = wr_poster_slot(event);
    AcquireSRWLockExclusive(&wr_poster_lock);
    if (wr_posters[slot].event == (uintptr_t)event) {
        p = wr_posters[slot];
        memset(&wr_posters[slot], 0, sizeof(p));
    }
    ReleaseSRWLockExclusive(&wr_poster_lock);
    return p;
}

/* ---- Ordinal ---- */

/* The object's warps so far in this tick (1 for the first), 0 when the table is full. */
static uint32_t wr_ordinal(uint64_t key) {
    if (wr_tick != stats.issued) {
        wr_tick = stats.issued;
        memset(wr_slots, 0, sizeof(wr_slots));
    }
    unsigned h = (unsigned)(lockstep_mix(key) & (WR_ORDINALS - 1));
    for (unsigned n = 0; n < WR_ORDINALS / 2; n++, h = (h + 1) & (WR_ORDINALS - 1)) {
        if (wr_slots[h].key == key) {
            return ++wr_slots[h].count;
        }
        if (!wr_slots[h].key) {
            wr_slots[h].key = key;
            wr_slots[h].count = 1;
            return 1;
        }
    }
    return 0;
}
