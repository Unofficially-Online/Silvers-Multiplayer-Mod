/* NPC enqueue: binds a speech request to the lines X4 later speaks for it.
 * The speech enqueue entry is hooked. Inside a traced NPC speech action the request, its speaker, recipients
 * and line IDs get a row, and the speaker remembers the request, so later SpeakNextLine calls are credited to
 * it. Arguments and the result pass through unchanged.
 * Turn on: native_gate_npc_diag (diagnostic, off). Limits: UI thread only; 512 rows, 64 lines per request.
 * History: docs/native/history/npc_enqueue.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/npc/lua/npc_enqueue_lua.h.
 *   npc_enqueue_run(...)                called by X4: the patched speech enqueue entry (thunk slot 1216)
 *   npc_enqueue_install(), _restore()   determinism/scripts/interrupt.h, with native_gate_npc_diag
 *   lua_npc_enqueue, _clear             the NPC_ENQUEUE rows */

/* ---- Samples ---- */

#define NPC_ENQUEUE_ENTRY 0x561a10u
#define NPC_ENQUEUE_LIMIT 512u
#define NPC_ENQUEUE_LINES 64u
typedef unsigned char (*npc_enqueue_fn)(void *, void *, int, unsigned char, void *, void *, unsigned, void *);
typedef struct {
    uint64_t tick, ordinal, action, exec, saved, recipients[2], before, after;
    int priority;
    unsigned interrupt, flags, count, result;
    uint32_t lines[NPC_ENQUEUE_LINES][2];
} npc_enqueue_sample;
static npc_enqueue_sample npc_enqueues[NPC_ENQUEUE_LIMIT];
static unsigned npc_enqueue_count;
static uint64_t npc_enqueue_calls, npc_enqueue_original_word, npc_enqueue_patched_word;
static int npc_enqueue_installed, npc_enqueue_restored;

/* ---- Observer ---- */

static int npc_enqueue_recipient(void *entity, uint64_t *saved) {
    uint64_t id;
    *saved = 0;
    if (!entity) {
        return 1;
    }
    if (!x4_component_read_runtime_id_at((unsigned char *)entity, &id, 8) || !id) {
        return 0;
    }
    *saved = world_identity_lookup(id);
    return *saved != 0;
}
static unsigned char npc_enqueue_observe(npc_enqueue_fn original, void *self, void *vector, int priority,
                                         unsigned char interrupt, void *recipient, void *source,
                                         unsigned flags, void *text, uint64_t *rng) {
    if (!stats.active || boot_phase != 3 || GetCurrentThreadId() != ui_thread) {
        return original(self, vector, priority, interrupt, recipient, source, flags, text);
    }
    uint64_t entity;
    uintptr_t span[3];
    int owned = npc_speech_owner != NULL;
    if (!owned) {
        /* Another caller uses this speaker: clear its NPC owner first, as the call may speak at once. */
        npc_speaker *speaker = NULL;
        if (read_local((unsigned char *)self + 8, &entity, 8) && entity) {
            speaker = npc_speaker_find(self, entity, 0);
        }
        if (!speaker) {
            return original(self, vector, priority, interrupt, recipient, source, flags, text);
        }
        npc_speaker previous = *speaker;
        uint64_t serial = ++npc_request_serial;
        speaker->request_serial = serial;
        speaker->enqueue = speaker->origin = 0;
        unsigned char result = original(self, vector, priority, interrupt, recipient, source, flags, text);
        if (!result && speaker->request_serial == serial) {
            *speaker = previous;
        }
        return result;
    }
    if (npc_enqueue_count == NPC_ENQUEUE_LIMIT || !rng ||
        !read_local((unsigned char *)self + 8, &entity, 8) || !entity ||
        !read_local(vector, span, sizeof(span)) || span[1] < span[0] || span[2] < span[1] ||
        (span[1] - span[0]) % X4_SPEAK_LINE_SIZE ||
        (span[1] - span[0]) / X4_SPEAK_LINE_SIZE > NPC_ENQUEUE_LINES) {
        InterlockedIncrement64(&interrupt_failures);
        return original(self, vector, priority, interrupt, recipient, source, flags, text);
    }
    npc_speaker *speaker = npc_speaker_find(self, entity, 1);
    if (!speaker) {
        InterlockedIncrement64(&interrupt_failures);
        return original(self, vector, priority, interrupt, recipient, source, flags, text);
    }
    npc_enqueue_sample *s = &npc_enqueues[npc_enqueue_count++];
    memset(s, 0, sizeof(*s));
    s->tick = stats.issued;
    s->ordinal = ++npc_enqueue_calls;
    s->action = npc_speech_owner->state.ordinal;
    s->exec = npc_exec_current ? npc_exec_current->ordinal : 0;
    s->saved = world_identity_lookup(entity);
    s->priority = priority;
    s->interrupt = interrupt;
    s->flags = flags;
    s->count = (unsigned)((span[1] - span[0]) / 0x30);
    if (!s->saved || !npc_enqueue_recipient(recipient, &s->recipients[0]) ||
        !npc_enqueue_recipient(source, &s->recipients[1])) {
        InterlockedIncrement64(&interrupt_failures);
    }
    for (unsigned i = 0; i < s->count; i++) {
        if (!read_local((void *)(span[0] + i * 0x30), s->lines[i], 8)) {
            InterlockedIncrement64(&interrupt_failures);
        }
    }
    npc_speaker previous = *speaker;
    uint64_t serial = ++npc_request_serial;
    speaker->object = self;
    speaker->entity = entity;
    speaker->request_serial = serial;
    speaker->enqueue = s->ordinal;
    speaker->origin = s->action;
    s->before = *rng;
    s->result = original(self, vector, priority, interrupt, recipient, source, flags, text);
    s->after = *rng;
    if (!s->result && speaker->request_serial == serial) {
        *speaker = previous;
    }
    return (unsigned char)s->result;
}
/* presentation/ui/speech_local.h: a player's own lines are that player's. Its own hook here is off while
 * this one is on. */
static void spl_queue_note(void *data);
static unsigned char npc_enqueue_run(void *self, void *vector, int priority, unsigned char interrupt,
                                     void *recipient, void *source, unsigned flags, void *text) {
    spl_queue_note(self);
    return npc_enqueue_observe((npc_enqueue_fn)(thunk + 1216), self, vector, priority, interrupt, recipient,
                               source, flags, text, interrupt_rng());
}

/* ---- Patch ---- */

static int npc_enqueue_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(NPC_ENQUEUE_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(NPC_ENQUEUE_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(NPC_ENQUEUE_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(NPC_ENQUEUE_ENTRY), 8);
    return actual == expected;
}
static int npc_enqueue_restore(void) {
    if (!npc_enqueue_installed) {
        return 1;
    }
    npc_enqueue_restored = npc_enqueue_swap(npc_enqueue_patched_word, npc_enqueue_original_word);
    if (npc_enqueue_restored) {
        npc_enqueue_installed = 0;
    }
    return npc_enqueue_restored;
}
static int npc_enqueue_install(void) {
    if (!npc_speak_installed ||
        !hash_ok(X4P(NPC_ENQUEUE_ENTRY), 2929,
                 "d792806fec28f4635fd8411e3b085784c2ce27a47edd4f8065b971b4d7f0c568") ||
        !hash_ok(X4P(X4_RVA_SPEAK_ACTION_EXECUTE), 686,
                 "9b4b323f2f897ab13159e7c1bf9ecfc4575fb0d1e5e2b843cb960a7c15131a8e")) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 1248) - (intptr_t)(X4P(NPC_ENQUEUE_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(1216)) {
        return 0;
    }
    memcpy(&npc_enqueue_original_word, X4P(NPC_ENQUEUE_ENTRY), 8);
    npc_enqueue_patched_word = npc_enqueue_original_word;
    unsigned char *patch = (unsigned char *)&npc_enqueue_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!npc_enqueue_swap(npc_enqueue_original_word, npc_enqueue_patched_word)) {
        return 0;
    }
    npc_enqueue_installed = 1;
    return 1;
}
