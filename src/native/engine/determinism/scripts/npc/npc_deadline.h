/* NPC deadline: speech lines complete on the game clock, not when one PC's sound ends.
 * X4's speech ticker ends a voiced line when the local audio reports it finished. A stub there routes every
 * eligible finished line through X4's own deadline check, so the line ends at start + duration on the game
 * clock on every client.
 * Turn on: native_gate_speech_game_time (on in every session; a failure is stop 120).
 * native_gate_npc_deadline (excluded) is the older experiment for traced NPC requests.
 * Limits: a flagged line, or audio ready only after the deadline, keeps X4's own path.
 * History: docs/native/history/npc_deadline.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/npc/lua/npc_deadline_lua.h.
 *   speech_time_arm()                   the probe, before the first gated frame (a reload arms again)
 *   npc_deadline_route(self, audio)     called from the stub (thunk slot 1344) in the speech ticker
 *   npc_deadline_install(), _restore()  determinism/scripts/interrupt.h (the experiment; restore for both)
 *   speech_time_status(), _row_text()   the SPEECH_TIME status row and rows
 *   lua_npc_deadline, _clear            the experiment's NPC_DEADLINE rows */

/* ---- The NPC deadline experiment: samples ---- */

#define NPC_DEADLINE_WORD 0x563e80u
#define NPC_DEADLINE_LIMIT 512u
typedef struct {
    uint64_t tick, ordinal, enqueue, origin, saved, start, duration, clock;
    uint32_t page, line;
    unsigned early;
} npc_deadline_sample;
static npc_deadline_sample npc_deadlines[NPC_DEADLINE_LIMIT];
static unsigned npc_deadline_count;
static uint64_t npc_deadline_calls, npc_deadline_foreign;
static volatile LONG64 npc_deadline_seen, npc_deadline_foreign_thread;
static unsigned __int128 npc_deadline_original, npc_deadline_patched;
static int npc_deadline_installed, npc_deadline_restored;

/* ---- Speech on the game clock (native_gate_speech_game_time) ---- */

#define SPEECH_TIME_STOP_REASON 120u
#define SPEECH_TIME_RING 256u
typedef struct {
    uint64_t tick, key, duration, start, clock;
    uint32_t page, line;
    unsigned klass, early;
} speech_time_row_t;
static speech_time_row_t speech_time_rows[SPEECH_TIME_RING];
static volatile LONG speech_time_armed;
static volatile LONG64 speech_time_published, speech_time_routed, speech_time_flagged, speech_time_unportable,
        speech_time_foreign_thread, speech_time_failures;
/* 1: X4's deadline check ends this line. Eligible: state 5, no timer or interruption flag, the audio's length
 * equal to the duration, a sane clock. A flagged line keeps X4's path; an unreadable one is a failure. */
static int speech_time_route(void *self, void *audio) {
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&speech_time_foreign_thread);
    }
    uint64_t entity = 0, clock, ready;
    npc_speak_state state;
    unsigned char flags[3];
    if (!read_local((unsigned char *)self + 8, &entity, 8) || !npc_speak_read(self, &state) ||
        !read_local((unsigned char *)self + 0x90, flags, 3) ||
        !read_local(X4P(X4_RVA_TIMER_BASE_UNPAUSED_REAL_TIME), &clock, 8) || !audio ||
        !x4_audio_source_read_ready_duration_at((unsigned char *)audio, &ready, 8)) {
        InterlockedIncrement64(&speech_time_failures);
        return 0;
    }
    if (flags[0] || flags[1] || flags[2]) {
        InterlockedIncrement64(&speech_time_flagged);
        return 0;
    }
    double duration, start, now;
    memcpy(&duration, &state.duration, 8);
    memcpy(&start, &state.start, 8);
    memcpy(&now, &clock, 8);
    if (state.state != X4_ENTITY_SPEAK_DATA_STATE_VOICED_LINE_PLAYING || ready != state.duration ||
        !isfinite(duration) || duration <= 0 || !isfinite(start) || !isfinite(now) || now < start ||
        !isfinite(start + duration)) {
        InterlockedIncrement64(&speech_time_failures);
        return 0;
    }
    unsigned klass = WORLD_KEY_NONE;
    uint64_t key = entity ? world_identity_key(entity, &klass) : 0;
    if (!key) {
        InterlockedIncrement64(&speech_time_unportable);
    }
    speech_time_row_t *r = &speech_time_rows[speech_time_published % SPEECH_TIME_RING];
    r->tick = stats.issued;
    r->key = key;
    r->klass = key ? klass : WORLD_KEY_NONE;
    r->page = state.page;
    r->line = state.line;
    r->duration = state.duration;
    r->start = state.start;
    r->clock = clock;
    r->early = now < start + duration;
    InterlockedIncrement64(&speech_time_published);
    InterlockedIncrement64(&speech_time_routed);
    return 1;
}
static int speech_time_row_text(uint64_t index, char *out, size_t capacity) {
    static const char *const kinds[3] = {"saved", "created", "none"};
    LONG64 published = InterlockedCompareExchange64(&speech_time_published, 0, 0);
    if ((LONG64)index >= published) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    if (published > (LONG64)SPEECH_TIME_RING && index < (uint64_t)(published - (LONG64)SPEECH_TIME_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
    } else {
        const speech_time_row_t *r = &speech_time_rows[index % SPEECH_TIME_RING];
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_hex64(&row, "key", r->key);
        status_text(&row, "kind", kinds[r->klass < 3 ? r->klass : 2]);
        status_uint(&row, "page", r->page);
        status_uint(&row, "line", r->line);
        status_hex64(&row, "duration", r->duration);
        status_hex64(&row, "start", r->start);
        status_hex64(&row, "clock", r->clock);
        status_uint(&row, "early", r->early);
    }
    return status_end(&row);
}
static int speech_time_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", speech_time_armed);
    status_int(&row, "installed", npc_deadline_installed);
    status_i64(&row, "routed", speech_time_routed);
    status_i64(&row, "flagged", speech_time_flagged);
    status_i64(&row, "unportable", speech_time_unportable);
    status_i64(&row, "foreign_thread", speech_time_foreign_thread);
    status_i64(&row, "failures", speech_time_failures);
    status_i64(&row, "rows", speech_time_published);
    return status_end(&row);
}

/* ---- Routing: speech time, else the experiment ---- */

static int npc_deadline_route(void *self, void *audio) {
    if (!stats.active || boot_phase != 3) {
        return 0;
    }
    if (speech_time_armed) {
        return speech_time_route(self, audio);
    }
    InterlockedIncrement64(&npc_deadline_seen);
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&npc_deadline_foreign_thread);
        return 0;
    }
    uint64_t entity;
    if (!read_local((unsigned char *)self + 8, &entity, 8) || !entity) {
        InterlockedIncrement64(&interrupt_failures);
        return 0;
    }
    npc_speaker *speaker = npc_speaker_find(self, entity, 0);
    if (!speaker || !speaker->active_enqueue) {
        ++npc_deadline_foreign;
        return 0;
    }
    npc_speak_state state;
    unsigned char flags[3];
    uint64_t clock, ready, saved = world_identity_lookup(entity);
    if (!saved || !speaker->active_valid || !speaker->ready_count ||
        speaker->ready_serial != speaker->active_serial ||
        speaker->ready_start_event != speaker->active_start_event ||
        npc_deadline_count == NPC_DEADLINE_LIMIT || !npc_speak_read(self, &state) || state.state != 5 ||
        state.page != speaker->active_page || state.line != speaker->active_line ||
        state.start != speaker->active_start || !read_local((unsigned char *)self + 0x90, flags, 3) ||
        flags[0] || flags[1] || flags[2] ||
        !read_local(X4P(X4_RVA_TIMER_BASE_UNPAUSED_REAL_TIME), &clock, 8) || !audio ||
        !read_local((unsigned char *)audio + 0x110, &ready, 8) || ready != state.duration ||
        ready != speaker->ready_duration) {
        InterlockedIncrement64(&interrupt_failures);
        return 0;
    }
    double duration, start, now;
    memcpy(&duration, &state.duration, 8);
    memcpy(&start, &state.start, 8);
    memcpy(&now, &clock, 8);
    if (!isfinite(duration) || duration <= 0 || !isfinite(start) || !isfinite(now) || now < start ||
        !isfinite(start + duration)) {
        InterlockedIncrement64(&interrupt_failures);
        return 0;
    }
    npc_deadline_sample *s = &npc_deadlines[npc_deadline_count++];
    memset(s, 0, sizeof(*s));
    s->tick = stats.issued;
    s->ordinal = ++npc_deadline_calls;
    s->enqueue = speaker->active_enqueue;
    s->origin = speaker->active_origin;
    s->saved = saved;
    s->page = state.page;
    s->line = state.line;
    s->duration = state.duration;
    s->start = state.start;
    s->clock = clock;
    s->early = now < start + duration;
    return 1;
}

/* ---- Stub and patch ---- */

static size_t npc_deadline_stub(unsigned char *out, size_t capacity, void *helper, void *fallthrough,
                                void *immediate, void *deadline) {
    if (capacity < 320) {
        return 0;
    }
    unsigned char *p = out, *not_finished, *use_deadline;
#define NPC_EMIT(...)                                \
    do {                                             \
        const unsigned char bytes[] = {__VA_ARGS__}; \
        memcpy(p, bytes, sizeof(bytes));             \
        p += sizeof(bytes);                          \
    } while (0)
#define NPC_ABS_JUMP(target)              \
    do {                                  \
        NPC_EMIT(0xff, 0x25, 0, 0, 0, 0); \
        memcpy(p, &(target), 8);          \
        p += 8;                           \
    } while (0)
    NPC_EMIT(0x41, 0x83, 0xba, 0x28, 0x01, 0, 0, 0x0b); /* Original cmp [r10+128],11 exactly once. */
    NPC_EMIT(0x0f, 0x85);
    not_finished = p;
    memset(p, 0, 4);
    p += 4;
    NPC_EMIT(0x9c, 0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53);
    NPC_EMIT(0x48, 0x81, 0xec, 0x80, 0, 0, 0); /* Aligned body RSP; 32 shadow + 96 XMM spills. */
    for (unsigned i = 0; i < 6; i++) {
        NPC_EMIT(0xf3, 0x0f, 0x7f, 0x44 + (i << 3), 0x24, 0x20 + i * 16);
    }
    NPC_EMIT(0x48, 0x8b, 0xcf, 0x49, 0x8b, 0xd2, 0x48, 0xb8);
    memcpy(p, &helper, 8);
    p += 8;
    NPC_EMIT(0xff, 0xd0, 0x84, 0xc0);
    NPC_EMIT(0x0f, 0x85);
    use_deadline = p;
    memset(p, 0, 4);
    p += 4;
    for (unsigned route = 0; route < 2; route++) {
        if (route) {
            int32_t rel = (int32_t)(p - (use_deadline + 4));
            memcpy(use_deadline, &rel, 4);
        }
        for (unsigned i = 0; i < 6; i++) {
            NPC_EMIT(0xf3, 0x0f, 0x6f, 0x44 + (i << 3), 0x24, 0x20 + i * 16);
        }
        NPC_EMIT(0x48, 0x81, 0xc4, 0x80, 0, 0, 0, 0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x5a, 0x59,
                 0x58, 0x9d);
        void *target = route ? deadline : immediate;
        NPC_ABS_JUMP(target);
    }
    int32_t rel = (int32_t)(p - (not_finished + 4));
    memcpy(not_finished, &rel, 4);
    NPC_ABS_JUMP(fallthrough);
#undef NPC_ABS_JUMP
#undef NPC_EMIT
    return (size_t)(p - out);
}
static int npc_deadline_swap(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(NPC_DEADLINE_WORD), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(NPC_DEADLINE_WORD)), expected, value);
    VirtualProtect(X4P(NPC_DEADLINE_WORD), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(NPC_DEADLINE_WORD), 16);
    return actual == expected;
}
static int npc_deadline_restore(void) {
    if (!npc_deadline_installed) {
        return 1;
    }
    npc_deadline_restored = npc_deadline_swap(npc_deadline_patched, npc_deadline_original);
    if (npc_deadline_restored) {
        npc_deadline_installed = 0;
    }
    return npc_deadline_restored;
}
/* The stub's unwind entry (x4/unwind.h), in the ticker's frame: after the cmp and its jne, the flags and
 * rax..r11 pushed, then 0x80. */
static int npc_deadline_unwind(const unsigned char *stub) {
    static const unwind_op_t ops[9] = {
            UNWIND_ALLOC(15, 8),     UNWIND_PUSH(16, UW_RAX), UNWIND_PUSH(17, UW_RCX),
            UNWIND_PUSH(18, UW_RDX), UNWIND_PUSH(20, UW_R8),  UNWIND_PUSH(22, UW_R9),
            UNWIND_PUSH(24, UW_R10), UNWIND_PUSH(26, UW_R11), UNWIND_ALLOC(33, 0x80)};
    return unwind_stub_add("npc_deadline", stub, 320, NPC_DEADLINE_WORD + 5u, ops, 9) != NULL;
}
/* observers 1: the experiment with its readiness and finish observers; 0: speech time alone. */
static int npc_deadline_patch(int observers) {
    const unsigned char expected[16] = {0x84, 0xcb, 0, 0, 0,    0x41, 0x83, 0xba,
                                        0x28, 1,    0, 0, 0x0b, 0x0f, 0x84, 0xde};
    unsigned char original[1555];
    memcpy(original, X4P(X4_RVA_ENTITY_SPEAK_DATA_TICK_HEAD), sizeof(original));
    if (npc_ready_installed) {
        if (*(unsigned __int128 *)(X4P(NPC_READY_WORD)) != npc_ready_patched) {
            return 0;
        }
        memcpy(original + NPC_READY_WORD - 0x563d30, &npc_ready_original, 16);
    } else if (observers) {
        return 0;
    }
    if ((observers && !npc_finish_installed) || !IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE128) ||
        !hash_ok(original, 1555, "8567c0d7897abe3c839a6485e88f7330b1061d635d422a50ce9d8fce0c0ee576") ||
        memcmp(X4P(NPC_DEADLINE_WORD), expected, 16)) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 1344) - (intptr_t)(X4P(0x563e8a));
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(1344)) {
        return 0;
    }
    if (!npc_deadline_unwind(thunk + 1344)) {
        return 0;
    }
    memcpy(&npc_deadline_original, X4P(NPC_DEADLINE_WORD), 16);
    npc_deadline_patched = npc_deadline_original;
    unsigned char *patch = (unsigned char *)&npc_deadline_patched;
    patch[5] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 6, &rel, 4);
    memset(patch + 10, 0x90, 3);
    if (!npc_deadline_swap(npc_deadline_original, npc_deadline_patched)) {
        return 0;
    }
    npc_deadline_installed = 1;
    return 1;
}
static int npc_deadline_install(void) {
    return npc_deadline_patch(1);
}
/* UI thread, before the first gated frame; a loading-UI reload re-arms the owned patch. */
static int speech_time_arm(void) {
    if (speech_time_armed) {
        return stats.active && npc_deadline_installed;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!npc_deadline_installed && !npc_deadline_patch(0)) {
        return 0;
    }
    InterlockedExchange(&speech_time_armed, 1);
    return 1;
}
