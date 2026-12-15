/* World created, part: the load stacks diagnostic. */

/* ---- Load stacks (diagnostic) ---- */

/* native_gate_created_load_stacks = <runtime ID>: each load note from that ID on records its call stack; the
 * seal writes them as CREATED_LOAD_STACK rows (X4.exe RVAs, @ before an address outside it). */
#define CREATED_LOAD_STACKS 65536u
#define CREATED_LOAD_FRAMES 28u
typedef struct {
    uint64_t runtime;
    uint32_t n, thread;
    uint64_t frame[CREATED_LOAD_FRAMES];
} created_load_stack_t;
static created_load_stack_t *created_load_stack;
static uint64_t created_load_stack_min;
static volatile LONG created_load_stack_n;
static unsigned
        created_load_chosen;   /* the resolve's load-created objects (created_load[0..n), runtime IDs) */
static void (*created_stack_sink)(const char *, int);
static void *created_alloc(size_t bytes);
static int created_load_stacks_arm(uint64_t min) {
    if (!min) {
        return 0;
    }
    if (!created_load_stack &&
        !(created_load_stack = created_alloc(sizeof(*created_load_stack) * CREATED_LOAD_STACKS))) {
        return 0;
    }
    SESSION_BUFFER(created_load_stack);
    created_load_stack_min = min;
    return 1;
}
static void created_load_stack_note(uint64_t runtime) {
#ifndef CREATED_OWN_PLATFORM
    LONG i = InterlockedIncrement(&created_load_stack_n) - 1;
    if (created_load_stack_min == 1u) {
        i = (LONG)((unsigned long)i %
                   CREATED_LOAD_STACKS);   /* 1: a ring of the last notes (a load assigns new IDs) */
    }
    if (i < 0 || i >= (LONG)CREATED_LOAD_STACKS) {
        return;
    }
    void *f[CREATED_LOAD_FRAMES];
    USHORT n = unwind_capture(2, CREATED_LOAD_FRAMES, f, NULL);
    created_load_stack_t *s = &created_load_stack[i];
    s->thread = (uint32_t)GetCurrentThreadId();
    s->n = n;
    for (USHORT k = 0; k < n; k++) {
        s->frame[k] = (uint64_t)(uintptr_t)f[k];
    }
    MemoryBarrier();
    s->runtime = runtime;
#else
    (void)runtime;   /* the Windows diagnostic only */
#endif
}
static void created_load_stacks_flush(void) {
    if (!created_load_stack || !created_stack_sink) {
        return;
    }
    {
        char head[200];
        int n = snprintf(head, sizeof(head),
                         "[X4LAN] NATIVE_GATE CREATED_LOAD_STACK_SUMMARY min=%llu noted=%ld chosen=%u\r\n",
                         (unsigned long long)created_load_stack_min, (long)created_load_stack_n,
                         created_load_chosen);
        if (n > 0) {
            created_stack_sink(head, n);
        }
    }
    LONG count = InterlockedCompareExchange(&created_load_stack_n, 0, 0);
    if (count > (LONG)CREATED_LOAD_STACKS) {
        count = CREATED_LOAD_STACKS;
    }
    const uintptr_t base = (uintptr_t)image;
    for (LONG i = 0; i < count; i++) {
        const created_load_stack_t *s = &created_load_stack[i];
        char line[1024];
        if (created_load_stack_min == 1u) {   /* the ring: only the notes of objects the load created */
            unsigned k = 0;
            while (k < created_load_chosen && created_load[k].runtime != s->runtime) {
                ++k;
            }
            if (k == created_load_chosen) {
                continue;
            }
        }
        int at = snprintf(
                line, sizeof(line),
                "[X4LAN] NATIVE_GATE CREATED_LOAD_STACK index=%ld of=%ld runtime=%llx thread=%u frames=",
                (long)i, (long)created_load_stack_n, (unsigned long long)s->runtime, s->thread);
        for (uint32_t k = 0; k < s->n && at > 0 && at < (int)sizeof(line) - 40; k++) {
            const uint64_t a = s->frame[k];
            at += snprintf(
                    line + at, sizeof(line) - (size_t)at,
                    base && a >= base && X4RB(base, a) < 0x8000000u ? "%s%llx" : "%s@%llx", k ? "," : "",
                    (unsigned long long)(base && a >= base && X4RB(base, a) < 0x8000000u ? X4RB(base, a)
                                                                                         : a));
        }
        if (at > 0 && at < (int)sizeof(line) - 2) {
            line[at++] = '\r';
            line[at++] = '\n';
            created_stack_sink(line, at);
        }
    }
}
