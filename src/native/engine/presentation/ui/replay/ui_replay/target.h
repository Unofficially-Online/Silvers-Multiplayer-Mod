/* UI replay, part: the soft target's two blocks: the route walk, the two stubs, the cycling hint. */

/* ---- Soft target: the two blocks of 0xaecb60 ---- */

/* Outside the local phases the UI's target manager writes too, when its element dies with its component: that
 * is presentation and follows this client's view. The simulation's own writes are MD's set_player_target and
 * clear_player_target, named by the return addresses above 0xaecb60. So, outside a local phase:
 *   MD on the stack                      stock at once (target_md=; target_passed counts every stock call)
 *   the replay applying, past the window  stock at once
 *   anything else on the frame thread    the UI's own: an event of this client's slot (target_ui=)
 *   anything else elsewhere              refused, nothing runs anywhere (target_ui=../n)
 * A route the walk cannot unwind is "not MD": captured or refused, never applied on one client. */
#ifndef X4MP_RUST_UI_REPLAY /* this part's C; Rust: src/native/rust/engine/presentation/ui/replay */
static volatile LONG64 uirep_target_ui, uirep_target_ui_refused, uirep_target_md, uirep_route_faults;
static uint32_t uirep_route_last[UIREP_ROUTE_SHOWN];
static unsigned uirep_route_last_count;
static volatile int uirep_route_reached; /* the last walk got to the stride (tests) */
static unsigned (*uirep_route_override)(unsigned site, uint32_t *frames,
                                        unsigned capacity); /* tests: the frames above 0xaecb60 */
#endif /* X4MP_RUST_UI_REPLAY */
/* The image return addresses above a context inside an image function, by the unwind tables (X4's own
 * .pdata), at most capacity; frames outside the image (a hook of ours) are unwound and not listed; stops at
 * the first frame without a table. */
/* C in both builds: the tests' entry with a C CONTEXT (Rust's walk: routes_walk.rs unwind, the same loop). */
static __attribute__((unused)) unsigned uirep_route_unwind(CONTEXT *c, const unsigned char *base,
                                                           uint32_t *frames, unsigned capacity) {
    unsigned n = 0;
    for (unsigned step = 0; n < capacity && step < 2 * UIREP_ROUTE_DEPTH; step++) {
        DWORD64 module = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c->Rip, &module, NULL);
        if (!fn) {
            break;
        }
        PVOID handler = NULL;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, module, c->Rip, fn, c, &handler, &frame, NULL);
        uintptr_t rip = (uintptr_t)c->Rip;
        if (!rip) {
            break;
        }
        if (rip >= (uintptr_t)base && X4RB(base, rip) < VPL_IMAGE_SPAN) {
            frames[n++] = (uint32_t)(X4RB(base, rip));
        }
    }
    return n;
}
#ifndef X4MP_RUST_UI_REPLAY
/* From the stub: our frames by their tables up to the stride (on the replay's page, no table), which runs in
 * 0xaecb60's own frame and moves no stack before its call, so the unwound context is 0xaecb60's at the block;
 * it goes on from the block's resume (inside 0xaecb60's range and not an epilogue, unlike the patched site's
 * jump). A fault counts and ends the walk. */
static __attribute__((noinline)) unsigned uirep_route_walk(unsigned site, uint32_t *frames,
                                                           unsigned capacity) {
    CONTEXT c;
    volatile unsigned n = 0;
    uirep_route_reached = 0;
    __try {
        uintptr_t page = (uintptr_t)uirep_page;
        unsigned own = 0;
        int reached = 0;
        RtlCaptureContext(&c);
        while (page && own < UIREP_ROUTE_OWN) {
            if ((uintptr_t)c.Rip >= page && (uintptr_t)c.Rip < page + UIREP_PAGE) {
                reached = 1;
                break;
            }
            DWORD64 module = 0;
            PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &module, NULL);
            if (!fn) {
                break;
            }
            PVOID handler = NULL;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, module, c.Rip, fn, &c, &handler, &frame, NULL);
            ++own;
        }
        if (reached) {
            uirep_route_reached = 1;
            c.Rip = (DWORD64)(uintptr_t)(X4B(pnat_base, uirep_sites[site].resume));
            n = uirep_route_unwind(&c, pnat_base, frames, capacity);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        InterlockedIncrement64(&uirep_route_faults);
        n = 0;
    }
    return n;
}
/* What a block's call is: the capture of this client's slot, the stock function at once, or nothing. */
static int uirep_target_route(unsigned site) {
    if (uirep_capture_now()) {
        return UIREP_ROUTE_CAPTURE; /* a local phase */
    }
    if (InterlockedCompareExchange(&uirep_replaying, 0, 0) || uirep_stopped) {
        return UIREP_ROUTE_STOCK;
    }
    uint32_t frames[UIREP_ROUTE_DEPTH];
    unsigned n = uirep_route_override ? uirep_route_override(site, frames, UIREP_ROUTE_DEPTH)
                                      : uirep_route_walk(site, frames, UIREP_ROUTE_DEPTH);
    if (n > UIREP_ROUTE_DEPTH) {
        n = UIREP_ROUTE_DEPTH;
    }
    for (unsigned i = 0; i < n; i++) {
        if (frames[i] == UIREP_MD_SET_RETURN || frames[i] == UIREP_MD_CLEAR_RETURN) {
            InterlockedIncrement64(&uirep_target_md);
            return UIREP_ROUTE_STOCK;
        }
    }
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&uirep_target_ui_refused);
        return UIREP_ROUTE_REFUSE;
    }
    uirep_route_last_count = n < UIREP_ROUTE_SHOWN ? n : UIREP_ROUTE_SHOWN;
    memcpy(uirep_route_last, frames, uirep_route_last_count * sizeof(*frames));
    InterlockedIncrement64(&uirep_target_ui);
    return UIREP_ROUTE_CAPTURE;
}
static uint64_t uirep_component_id(const unsigned char *component) {
    uint64_t id = 0;
    if (component) {
        read_local(component + UIREP_ID, &id, 8);
    }
    return id;
}
static void uirep_set_hint(uint64_t id) {
    *(volatile uint64_t *)(X4B(pnat_base, UIREP_LAST_TARGET)) = id;
}
static uint64_t uirep_get_hint(void) {
    return *(volatile uint64_t *)(X4B(pnat_base, UIREP_LAST_TARGET));
}
static void uirep_target_set_stub(unsigned char *component, unsigned char *element) {
    unsigned char flag = 0, offset[UIREP_OFFSET];
    memset(offset, 0, sizeof(offset));
    read_local(element + UIREP_ELEMENT_FLAG, &flag, 1);
    read_local(element + UIREP_ELEMENT_OFFSET, offset, UIREP_OFFSET);
    const int route = uirep_target_route(UIREP_S_TARGET_SET);
    if (route == UIREP_ROUTE_STOCK) {
        InterlockedIncrement64(&uirep_target_passed);
        uirep_fn.target_set(component + UIREP_ASSOCIATION, offset, flag);
        return;
    }
    if (route == UIREP_ROUTE_REFUSE) {
        return;
    }
    uint64_t id = uirep_component_id(component);
    unsigned char data[UIREP_REF + 1 + UIREP_OFFSET];
    uirep_put_ref(data, id);
    data[UIREP_REF] = flag;
    memcpy(data + UIREP_REF + 1, offset, UIREP_OFFSET);
    if (uirep_push(UIREP_OP_TARGET_SET, data, sizeof(data))) {
        uirep_set_hint(id);
    }
}
static void uirep_target_clear_stub(unsigned char *component) {
    const int route = uirep_target_route(UIREP_S_TARGET_CLEAR);
    if (route == UIREP_ROUTE_STOCK) {
        InterlockedIncrement64(&uirep_target_passed);
        uirep_fn.target_clear(component + UIREP_ASSOCIATION);
        return;
    }
    if (route == UIREP_ROUTE_REFUSE) {
        return;
    }
    unsigned char data[UIREP_REF];
    uint64_t id = uirep_component_id(component);
    uirep_put_ref(data, id);
    if (uirep_push(UIREP_OP_TARGET_CLEAR, data, sizeof(data))) {
        uirep_set_hint(0);
    }
}
#endif /* X4MP_RUST_UI_REPLAY */
