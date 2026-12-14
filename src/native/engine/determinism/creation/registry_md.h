/* Registry MD: notes the construction script's MD events at X4's Lua event sink while a ship is pending.
 * The fixture's MD script marks each construction phase; a row pairs it with the reserved ship and thread.
 * Read its REGISTRY_MD rows to line a construction's phases up with the ship's first native updates.
 * Turn on: native_gate_registry_md_trace (diagnostic, off by default); it hooks the sink at gate start.
 * Limits: 128 events; it copies names only while X4 owns them and never re-evaluates an expression.
 * History: docs/native/history/registry_md.md */

/* How it works.
 * A jump at the sink's entry leads through thunk slot 2432 to registry_md_record, after X4 evaluated the
 * event: no X4 helper, registry preparation, seed or object change happens here. Each event of the
 * X4LAN_NativeConstruction namespace is noted before and after X4's own call, paired by order. */

/* Entry points (the lua_* one in lua/registry_md_lua.h).
 *   registry_md_install()        core/gate.c at boot (boot option bit 51), UI thread
 *   registry_md_record(...)      called by X4 through the thunk, for every Lua number event
 *   registry_md_next_order()     registry_native.h and the creation trace: one order for all their notes
 *   registry_md_restore()        core/gate.c at the stop
 *   registry_md_format(i, ...)   lua_registry_md: one REGISTRY_MD row
 *   registry_md_emit(...)        tests only
 * Switch: native_gate_registry_md_trace (diagnostic). */

/* ---- X4's code (9.00 addresses; the build table maps later builds) and limits ---- */

#define REGISTRY_MD_RVA X4_RVA_LUA_EVENT_SINK_RAISE_NUMBER
#define REGISTRY_MD_BIT (1ULL << 51)
#define REGISTRY_MD_CAPACITY 128u
#define REGISTRY_MD_NAME_BYTES 64u
#define REGISTRY_MD_SHA "0282b43031fdfcbe102ce450101f9e64d4da19cb44379eda4ade9f15a3204fb7"
#define REGISTRY_MD_ACTION_SHA "fa9788a77ad21d7b1e6b6ee7a333eff741723c8efe17b7dfeafab01ce1c9cb78"

/* ---- Records and state ---- */

/* X4's string: borrowed, valid only during the call. */
typedef struct {
    const char *data;
    uint64_t length;
} registry_md_string;
/* LuaEventSink_RaiseNumber(holder, name, payload). */
typedef unsigned char (*registry_md_fn)(void *, const registry_md_string *, uint64_t);
typedef struct {
    uint64_t order, pair, tick, handle, caller, payload, time, sink;
    unsigned edge, kind, phase, reads, error, ui, main, view, ready, result, pending, thread;
    char name[136];
} registry_md_event;
/* An event's error bits. */
enum registry_md_error {
    REGISTRY_MD_NAME = 1,
    REGISTRY_MD_UNKNOWN = 2,
    REGISTRY_MD_CALLER = 4,
    REGISTRY_MD_PHASE = 8,
    REGISTRY_MD_PENDING = 16,
    REGISTRY_MD_READ = 32,
    REGISTRY_MD_OVERFLOW = 128
};
/* Events under registry_md_lock; order, failures and open calls interlocked on any thread. */
static registry_md_event registry_md_events[REGISTRY_MD_CAPACITY];
static unsigned registry_md_count;
static volatile LONG64 registry_md_order, registry_md_failures;
static volatile LONG64 registry_md_open;
static LONG64 registry_md_restore_open, registry_md_peak;
static SRWLOCK registry_md_lock = SRWLOCK_INIT;
static int registry_md_installed, registry_md_restored, registry_md_owned, registry_md_restoring;
static uint64_t registry_md_original_word, registry_md_patched_word;
static void creation_md_note(unsigned, unsigned, unsigned, uint64_t, uint64_t, uint64_t, uint64_t, unsigned,
                             unsigned, unsigned, unsigned);

/* ---- Order and event name ---- */

static uint64_t registry_md_next_order(void) {
    return registry_md_installed ? (uint64_t)InterlockedIncrement64(&registry_md_order) : 0;
}
/* 1 when the name is ours: copied while X4 owns it; an unknown name of our namespace is kept as evidence. */
static int registry_md_name(const registry_md_string *source, registry_md_event *event) {
    static const char prefix[] = "X4LAN_NativeConstruction.";
    registry_md_string value;
    char beginning[sizeof(prefix) - 1];
    if (!source || !read_local(source, &value, sizeof(value))) {
        event->error |= REGISTRY_MD_NAME;
        return 1;
    }
    if (value.length < sizeof(beginning)) {
        return 0;
    }
    if (!value.data || !read_local(value.data, beginning, sizeof(beginning))) {
        event->error |= REGISTRY_MD_NAME;
        return 1;
    }
    if (memcmp(beginning, prefix, sizeof(beginning))) {
        return 0;
    }
    if (value.length >= REGISTRY_MD_NAME_BYTES ||
        !read_local(value.data, event->name, (size_t)value.length)) {
        event->error |= REGISTRY_MD_NAME;
        strcpy(event->name, "unsupported");
        return 1;
    }
    event->name[value.length] = 0;
    event->reads |= 1;
    if (value.length == strlen("X4LAN_NativeConstruction.Boundary") &&
        !memcmp(event->name, "X4LAN_NativeConstruction.Boundary", value.length)) {
        event->kind = 1;
    } else if (value.length == strlen("X4LAN_NativeConstruction.Builder") &&
               !memcmp(event->name, "X4LAN_NativeConstruction.Builder", value.length)) {
        event->kind = 2;
    } else if (value.length == strlen("X4LAN_NativeConstruction.Station") &&
               !memcmp(event->name, "X4LAN_NativeConstruction.Station", value.length)) {
        event->kind = 3;
    } else if (value.length == strlen("X4LAN_NativeConstruction.Storage") &&
               !memcmp(event->name, "X4LAN_NativeConstruction.Storage", value.length)) {
        event->kind = 4;
    } else {
        event->error |= REGISTRY_MD_UNKNOWN;
        int plain = 1;
        for (unsigned i = 0; i < value.length; i++) {
            unsigned char c = (unsigned char)event->name[i];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                  c == '.')) {
                plain = 0;
            }
        }
        if (!plain) {
            unsigned char raw[REGISTRY_MD_NAME_BYTES];
            memcpy(raw, event->name, (size_t)value.length);
            strcpy(event->name, "hex_");
            const char *hex = "0123456789abcdef";
            for (unsigned i = 0; i < value.length; i++) {
                event->name[4 + 2 * i] = hex[raw[i] >> 4];
                event->name[5 + 2 * i] = hex[raw[i] & 15];
            }
            event->name[4 + 2 * value.length] = 0;
        }
    }
    return 1;
}

/* ---- Context ---- */

/* The thread, its view and game time, the sink's target and the ready byte. */
static void registry_md_snapshot_context(registry_md_event *event, void *holder, void *slot) {
    unsigned char ready = 0, view = 0;
    void *sink = NULL, *type = NULL, *target = NULL;
    event->thread = GetCurrentThreadId();
    event->ui = event->thread == ui_thread;
    event->main = event->thread == main_thread;
    /* Read outside X4's lock: not the branch X4 takes. */
    if (read_local(X4P(0x38f0a52), &ready, 1)) {
        event->reads |= 2;
        event->ready = ready;
    }
    if (holder && read_local(holder, &sink, 8) && sink && read_local(sink, &type, 8) && type &&
        read_local((unsigned char *)type + 0x1f0, &target, 8)) {
        event->reads |= 4;
        event->sink = registry_local_rva(target);
    }
    if (slot) {
        if (x4_thread_state_read_view_selector_at((unsigned char *)slot, &view, 1)) {
            event->reads |= 8;
            event->view = view;
        }
        if (x4_thread_state_read_game_time_at((unsigned char *)slot, &event->time, 8)) {
            event->reads |= 16;
        }
    }
    if (event->reads != 31 || !event->sink || event->view > 1) {
        event->error |= REGISTRY_MD_READ;
    }
}
/* The same, with this thread's X4 record. */
static void registry_md_snapshot(registry_md_event *event, void *holder) {
    void **tls = NULL, *slot = NULL;
    if (!read_local((unsigned char *)NtCurrentTeb() + 0x58, &tls, 8) || !tls || !read_local(tls, &slot, 8)) {
        slot = NULL;
    }
    registry_md_snapshot_context(event, holder, slot);
}

/* ---- Hook ---- */

static void registry_md_append(registry_md_event *event) {
    AcquireSRWLockExclusive(&registry_md_lock);
    event->order = (uint64_t)InterlockedIncrement64(&registry_md_order);
    if (!event->edge) {
        event->pair = event->order;
    }
    if (registry_md_count == REGISTRY_MD_CAPACITY) {
        event->error |= REGISTRY_MD_OVERFLOW;
        InterlockedIncrement64(&registry_md_failures);
    } else {
        registry_md_events[registry_md_count++] = *event;
        if (event->error) {
            InterlockedIncrement64(&registry_md_failures);
        }
    }
    ReleaseSRWLockExclusive(&registry_md_lock);
    DWORD saved_error = GetLastError();
    creation_md_note(event->kind, event->phase, event->edge, event->order, event->tick, event->handle,
                     event->payload, event->pending, event->error, event->thread, event->reads);
    SetLastError(saved_error);
}
static unsigned char registry_md_observe(registry_md_fn original, void *holder,
                                         const registry_md_string *name, uint64_t payload, void *caller) {
    if (!registry_md_installed || !stats.active || boot_phase != 3 || !registry_is_observing()) {
        return original(holder, name, payload);
    }
    registry_md_event event = {0};
    event.tick = stats.issued;
    event.payload = payload;
    event.caller = registry_local_rva(caller);
    AcquireSRWLockShared(&registry_lock);
    for (unsigned i = 0; i < dynamic_ship_count; i++) {
        if (!dynamic_ships[i].bound_tick) {
            event.handle = dynamic_ships[i].handle;
            ++event.pending;
        }
    }
    ReleaseSRWLockShared(&registry_lock);
    if (!event.pending || !registry_md_name(name, &event)) {
        return original(holder, name, payload);
    }
    /* Admission is serialized with the restore, which never waits for X4's call; the thunk outlives it. */
    AcquireSRWLockExclusive(&registry_md_lock);
    int capture = registry_md_installed && stats.active && !registry_md_restoring;
    if (capture) {
        LONG64 open = InterlockedIncrement64(&registry_md_open);
        if (open > registry_md_peak) {
            registry_md_peak = open;
        }
        if (open > REGISTRY_MD_CAPACITY) {
            InterlockedIncrement64(&registry_md_failures);
        }
    }
    ReleaseSRWLockExclusive(&registry_md_lock);
    if (!capture) {
        return original(holder, name, payload);
    }
    if (event.pending != 1) {
        event.error |= REGISTRY_MD_PENDING;
    }
    if ((event.kind == 1 && event.caller != 0xc2095a) ||
        (event.kind >= 2 && event.kind <= 4 && event.caller != 0xc208cd) ||
        (event.caller != 0xc208cd && event.caller != 0xc2095a)) {
        event.error |= REGISTRY_MD_CALLER;
    }
    if (event.kind == 1) {
        if (payload >= 1 && payload <= 8) {
            event.phase = (unsigned)payload;
        } else {
            event.error |= REGISTRY_MD_PHASE;
        }
    } else if (event.kind >= 2 && event.kind <= 4 && !payload) {
        event.error |= REGISTRY_MD_PHASE;
    }
    registry_md_snapshot(&event, holder);
    registry_md_append(&event);
    unsigned char result = original(holder, name, payload);
    event.edge = 1;
    event.result = result;
    event.reads &= 1;
    event.error &= ~REGISTRY_MD_READ;
    registry_md_snapshot(&event, holder);
    registry_md_append(&event);
    InterlockedDecrement64(&registry_md_open);
    return result;
}
static unsigned char registry_md_record(void *holder, const registry_md_string *name, uint64_t payload) {
    return registry_md_observe((registry_md_fn)(thunk + 2432), holder, name, payload,
                               __builtin_return_address(0));
}

/* ---- Install and restore ---- */

/* Tests only: the hook's trampoline and jump, built from an image copy independently of the thunk page. */
static __attribute__((unused)) int registry_md_emit(unsigned char *trampoline, unsigned char *dispatch,
                                                    unsigned char *entry, void *target) {
    static const unsigned char prefix[] = {0x48, 0x89, 0x5c, 0x24, 0x08};
    if (memcmp(entry, prefix, sizeof(prefix))) {
        return 0;
    }
    memcpy(trampoline, entry, 5);
    trampoline[5] = 0xff;
    trampoline[6] = 0x25;
    memset(trampoline + 7, 0, 4);
    void *continuation = entry + 5;
    memcpy(trampoline + 11, &continuation, 8);
    dispatch[0] = 0xff;
    dispatch[1] = 0x25;
    memset(dispatch + 2, 0, 4);
    memcpy(dispatch + 6, &target, 8);
    return 1;
}
/* The entry's first 8 bytes from expected to value by compare-and-swap. */
static int registry_md_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(REGISTRY_MD_RVA), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(REGISTRY_MD_RVA)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(REGISTRY_MD_RVA), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(REGISTRY_MD_RVA), 8);
    return actual == expected;
}
static int registry_md_install(void) {
    if (!boot_mode || !world_identity_installed || !ai_installed || !path_installed || !(path_options & 1) ||
        GetModuleHandleW(L"x4lan_fixedtick_64.dll") || GetModuleHandleW(L"x4mp_physics.dll") ||
        !hash_ok(X4P(REGISTRY_MD_RVA), 162, REGISTRY_MD_SHA) ||
        !hash_ok(X4P(0xc20810), 884, REGISTRY_MD_ACTION_SHA)) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 2464) - (intptr_t)(X4P(REGISTRY_MD_RVA) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(2432)) {
        return 0;
    }
    memcpy(&registry_md_original_word, X4P(REGISTRY_MD_RVA), 8);
    registry_md_patched_word = registry_md_original_word;
    unsigned char *patch = (unsigned char *)&registry_md_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!registry_md_swap(registry_md_original_word, registry_md_patched_word)) {
        return 0;
    }
    registry_md_installed = registry_md_owned = 1;
    return 1;
}
static void registry_md_restore(void) {
    if (!registry_md_installed) {
        return;
    }
    AcquireSRWLockExclusive(&registry_md_lock);
    registry_md_restoring = 1;
    LONG64 open = InterlockedCompareExchange64(&registry_md_open, 0, 0);
    if (open > registry_md_restore_open) {
        registry_md_restore_open = open;
    }
    ReleaseSRWLockExclusive(&registry_md_lock);
    registry_md_restored = registry_md_swap(registry_md_patched_word, registry_md_original_word);
    if (registry_md_restored) {
        registry_md_installed = 0;
    }
}

/* ---- Row ---- */

static int registry_md_format(unsigned index, char *out, size_t capacity) {
    registry_md_event e;
    AcquireSRWLockShared(&registry_md_lock);
    int exists = index < registry_md_count;
    if (exists) {
        e = registry_md_events[index];
    }
    ReleaseSRWLockShared(&registry_md_lock);
    if (!exists) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    status_text(&row, "schema", "2");
    status_u64(&row, "order", e.order);
    status_u64(&row, "pair", e.pair);
    status_u64(&row, "tick", e.tick);
    status_hex64(&row, "handle", e.handle);
    status_uint(&row, "edge", e.edge);
    status_uint(&row, "kind", e.kind);
    status_uint(&row, "phase", e.phase);
    status_hex_u64(&row, "caller", e.caller);
    status_hex64(&row, "payload", e.payload);
    status_uint(&row, "ui", e.ui);
    status_uint(&row, "main", e.main);
    status_uint(&row, "thread", e.thread);
    status_uint(&row, "view", e.view);
    status_hex64(&row, "time", e.time);
    status_uint(&row, "ready", e.ready);
    status_hex_u64(&row, "sink", e.sink);
    status_hex(&row, "reads", e.reads);
    status_hex(&row, "error", e.error);
    status_uint(&row, "result", e.result);
    status_uint(&row, "pending", e.pending);
    status_text(&row, "name", e.name[0] ? e.name : "unsupported");
    return status_end(&row);
}
