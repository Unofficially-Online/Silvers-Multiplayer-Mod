/* Nav meshes, part. Keep the request's listener registers and original stack for the diagnostic. */

static void nmesh_req_hook(void *owner, void *box, void *rsi, void *r15);
__attribute__((used)) static void (*nmesh_req_hook_ptr)(void *, void *, void *, void *) = nmesh_req_hook;
/* X4's request after the two instructions on the trampoline. */
__attribute__((used)) static void *nmesh_req_resume;
#ifdef NMESH_C_BOUNDS_ENTRY
__attribute__((used)) static void (*nmesh_bounds_note_ptr)(void *) = nmesh_bounds_note;
#endif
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
#ifdef NMESH_C_BOUNDS_ENTRY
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
#endif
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
