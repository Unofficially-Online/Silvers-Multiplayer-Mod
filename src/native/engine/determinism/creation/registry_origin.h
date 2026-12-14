/* Registry origin: opens and closes origin scopes and fills a pending ship's provenance note.
 * A reserved ship's first AI update must name the script call that made it, so a refusal can be explained.
 * The AI, interrupt and radar hooks call enter and leave; the registry captures under its lock.
 * Turn on: native_gate_registry_md_trace (diagnostic, off by default) arms it at boot; scopes always open.
 * Limits: the first entry only, never retried; no waiting under X4's locks; an abort reads nothing of X4.
 * History: docs/native/history/registry_origin.md */

/* How it works.
 * Each hooked call opens a scope on its own stack, linked to the thread's previous one. When the registry
 * makes a pending entry inside it, the entry's note records the caller, the script, the thread's view and
 * time, and the RNG word before; leaving the scope adds the RNG word after. Everything is local evidence,
 * never a deterministic identity. */

/* Entry points (the lua_* one in lua/registry_origin_lua.h).
 *   registry_origin_enable()        core/gate.c at boot (boot option bit 51), UI thread
 *   registry_origin_enter / _leave  the AI, interrupt and radar hooks, around X4's original call
 *   registry_origin_abort(scope)    the same hooks' __finally, when the original throws
 *   registry_origin_capture(...)    registry_record_update (registry_native.h), under the registry lock
 *   registry_origin_close()         core/gate.c at the stop
 *   registry_origin_format(i, ...)  lua_registry_origin, at the stop drain: one origin row
 *   registry_origin_tls, _rng       the hooks and the creation RNG, before enter
 * Switch: native_gate_registry_md_trace (diagnostic). */

/* ---- State ---- */

/* The innermost open scope of this thread. */
static _Thread_local registry_origin_scope *registry_origin_current;
/* Under registry_lock: enabled at boot, closing from the stop, the open scopes and failures. */
static int registry_origin_enabled, registry_origin_closing;
static LONG64 registry_origin_open, registry_origin_restore_open, registry_origin_peak,
        registry_origin_failures;
/* A note's error bits. */
enum {
    ORIGIN_UNKNOWN = 1,
    ORIGIN_READ = 2,
    ORIGIN_OVERFLOW = 4,
    ORIGIN_CALLER = 8,
    ORIGIN_SCOPE = 16,
    ORIGIN_UNWIND = 32
};

/* ---- Thread record ---- */

/* X4's record of this thread (its first TLS slot). */
static void *registry_origin_tls(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58), *slot = NULL;
    if (slots) {
        read_local(slots, &slot, 8);
    }
    return slot;
}
/* The address of the thread's RNG word in that record. */
static uint64_t *registry_origin_rng(void *slot) {
    return slot ? (uint64_t *)((unsigned char *)slot + X4_OFF_THREAD_STATE_RNG_STATE) : NULL;
}

/* ---- Enable ---- */

static int registry_origin_enable(void) {
    if (!interrupt_origin_prepare() || !registry_origin_identity_pins()) {
        return 0;
    }
    AcquireSRWLockExclusive(&registry_lock);
    int ok = !registry_origin_closing && !registry_origin_open;
    if (ok) {
        registry_origin_enabled = 1;
    }
    ReleaseSRWLockExclusive(&registry_lock);
    return ok;
}

/* ---- Scope and note ---- */

/* Admitted only while a ship is pending, the session active and the boot done. */
static void registry_origin_enter(registry_origin_scope *s, unsigned source, uintptr_t caller, void *exec,
                                  void *context, void *program, uint64_t begin, uint64_t end, unsigned mode,
                                  void *tls, uint64_t *rng) {
    memset(s, 0, sizeof(*s));
    s->previous = registry_origin_current;
    registry_origin_current = s;
    s->source = source;
    s->caller = caller;
    s->exec = exec;
    s->context = context;
    s->program = program;
    s->begin = begin;
    s->end = end;
    s->mode = mode;
    s->tls = tls;
    s->rng = rng;
    registry_creation_origin_enter(s);
    s->creation_index = creation_range_enter(s);
    if (!registry_origin_enabled) {
        return;
    }
    AcquireSRWLockExclusive(&registry_lock);
    if (registry_origin_enabled && !registry_origin_closing && stats.active && boot_phase == 3 &&
        registry_has_pending()) {
        s->admitted = 1;
        ++registry_origin_open;
        if (registry_origin_open > registry_origin_peak) {
            registry_origin_peak = registry_origin_open;
        }
        if (registry_origin_open > REGISTRY_PENDING_CAPACITY) {
            ++registry_origin_failures;
        }
    }
    ReleaseSRWLockExclusive(&registry_lock);
}
/* With registry_lock held, when the pending entry is made. A failed first attempt is kept, never retried. */
static void registry_origin_capture(registry_pending_origin *n, void *object, uint64_t runtime) {
    if (!registry_origin_enabled) {
        return;
    }
    n->recorded = 1;
    registry_origin_identity_capture(&n->identity, object, runtime);
    registry_origin_scope *s = registry_origin_current;
    if (!s || !s->admitted) {
        n->error = ORIGIN_UNKNOWN;
        ++registry_origin_failures;
        return;
    }
    n->source = s->source;
    n->caller = registry_local_rva((void *)s->caller);
    n->caller_source = n->caller ? 2 : 3;
    if (s->source == REGISTRY_ORIGIN_RANGE) {
        interrupt_origin caller = interrupt_origin_read(s->caller);
        n->caller = caller.raw;
        n->verified_caller = caller.caller;
        n->caller_source = caller.source;
        if (caller.source != 1) {
            n->error |= ORIGIN_CALLER;
        }
    } else if (s->source == REGISTRY_ORIGIN_AI && n->caller == 0x106e3fb && interrupt_origin_ready &&
               interrupt_origin_owned()) {
        n->verified_caller = n->caller;
        n->caller_source = 1;
    }
    if (s->source == REGISTRY_ORIGIN_AI && n->caller_source != 1) {
        n->error |= ORIGIN_CALLER;
    }
    n->context = (uintptr_t)s->context;
    n->exec = (uintptr_t)s->exec;
    n->program = (uintptr_t)s->program;
    n->begin = s->begin;
    n->end = s->end;
    n->mode = s->mode;
    n->ui = GetCurrentThreadId() == ui_thread;
    void *type = NULL, *exec = NULL;
    unsigned char *entity = NULL;
    unsigned char view = 0;
    if (read_local(object, &type, 8)) {
        n->type = registry_local_rva(type);
        n->reads |= 1;
    }
    if (s->context && read_local((unsigned char *)s->context + 0x130, &exec, 8) && exec &&
        (!s->exec || exec == s->exec)) {
        n->reads |= 512;
        if (!s->exec) {
            n->exec = (uintptr_t)exec;
        }
    }
    if (n->exec && read_local((unsigned char *)(uintptr_t)n->exec + 0x18, &n->pc, 8)) {
        n->reads |= 2;
    }
    if (s->context && read_local((unsigned char *)s->context + 0x140, &n->context_pc, 8)) {
        n->reads |= 4;
    }
    if (s->context && read_local((unsigned char *)s->context + X4_OFF_AI_SCRIPT_CONTEXT_ENTITY, &entity, 8) &&
        entity && read_local(entity + 8, &n->entity, 8) && n->entity) {
        for (unsigned depth = 0; entity && depth < 16; depth++) {
            if (entity == object) {
                n->depth = depth;
                n->reads |= 8;
                break;
            }
            unsigned char *next = NULL;
            if (!x4_component_read_parent_at(entity, &next, 8) || next == entity) {
                break;
            }
            entity = next;
        }
    }
    n->script_hash = s->context ? ai_script(s->context, n->script) : 0;
    if (n->script_hash) {
        n->reads |= 16;
    } else {
        strcpy(n->script, "unsupported");
    }
    if (s->tls) {
        if (read_local((unsigned char *)s->tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, &view, 1)) {
            n->view = view;
            n->reads |= 32;
        }
        if (read_local((unsigned char *)s->tls + X4_OFF_THREAD_STATE_GAME_TIME, &n->time, 8)) {
            n->reads |= 64;
        }
    }
    if (s->rng && read_local(s->rng, &n->rng_before, 8)) {
        n->reads |= 128;
    }
    if ((n->reads & 767) != 767) {
        n->error |= ORIGIN_READ;
    }
    if (s->count == 16) {
        n->error |= ORIGIN_OVERFLOW;
    } else {
        s->notes[s->count++] = n;
    }
    if (n->error) {
        ++registry_origin_failures;
    }
}
static void registry_origin_leave(registry_origin_scope *s, uint64_t result) {
    if (s->closed) {
        InterlockedIncrement64(&registry_origin_failures);
        return;
    }
    creation_range_leave(s->creation_index, result);
    registry_creation_origin_end(s, result, 1);
    if (!s->admitted && !s->count) {
        s->closed = 1;
        registry_origin_current = s->previous;
        return;
    }
    AcquireSRWLockExclusive(&registry_lock);
    if (registry_origin_current != s) {
        ++registry_origin_failures;
    }
    for (unsigned i = 0; i < s->count; i++) {
        registry_pending_origin *n = s->notes[i];
        n->result = result;
        if (s->rng && read_local(s->rng, &n->rng_after, 8)) {
            n->reads |= 256;
        } else {
            n->error |= ORIGIN_READ;
            ++registry_origin_failures;
        }
        n->complete = 1;
    }
    if (s->admitted) {
        --registry_origin_open;
    }
    s->closed = 1;
    ReleaseSRWLockExclusive(&registry_lock);
    registry_origin_current = s->previous;
}
/* In the hook's __finally: X4's context, RNG and event memory may be gone, so only the scope's own notes are
 * touched. */
static void registry_origin_abort(registry_origin_scope *s) {
    if (s->closed) {
        return;
    }
    DWORD saved_error = GetLastError();
    creation_range_abort(s->creation_index);
    registry_creation_origin_end(s, 0, 0);
    AcquireSRWLockExclusive(&registry_lock);
    if (registry_origin_current != s) {
        ++registry_origin_failures;
    }
    if (s->admitted || s->count) {
        ++registry_origin_failures;
    }
    for (unsigned i = 0; i < s->count; i++) {
        s->notes[i]->error |= ORIGIN_UNWIND;
    }
    if (s->admitted) {
        if (registry_origin_open > 0) {
            --registry_origin_open;
        } else {
            ++registry_origin_failures;
        }
    }
    s->closed = 1;
    registry_origin_current = s->previous;
    ReleaseSRWLockExclusive(&registry_lock);
    SetLastError(saved_error);
}

/* ---- Stop and row ---- */

/* No waiting under X4's locks: a scope still open at the stop stays incomplete. Storage stays resident. */
static void registry_origin_close(void) {
    AcquireSRWLockExclusive(&registry_lock);
    registry_origin_closing = 1;
    if (registry_origin_open > registry_origin_restore_open) {
        registry_origin_restore_open = registry_origin_open;
    }
    ReleaseSRWLockExclusive(&registry_lock);
}
static int registry_origin_format(unsigned index, char *out, size_t capacity) {
    registry_pending_update p;
    AcquireSRWLockShared(&registry_lock);
    int exists = index < registry_pending_count;
    if (exists) {
        p = registry_pending[index];
    }
    ReleaseSRWLockShared(&registry_lock);
    if (!exists) {
        return 0;
    }
    registry_pending_origin n = p.origin;
    status_row row = status_begin(out, capacity);
    status_text(&row, "schema", "1");
    status_hex64(&row, "runtime", p.runtime);
    status_u64(&row, "order", p.order);
    status_uint(&row, "thread", p.thread);
    status_uint(&row, "recorded", n.recorded);
    status_uint(&row, "source", n.source);
    status_hex_u64(&row, "caller", n.caller);
    status_hex_u64(&row, "verified", n.verified_caller);
    status_uint(&row, "caller_source", n.caller_source);
    status_hex64(&row, "context", n.context);
    status_hex64(&row, "exec", n.exec);
    status_hex64(&row, "program", n.program);
    status_hex_u64(&row, "begin", n.begin);
    status_hex_u64(&row, "end", n.end);
    status_uint(&row, "mode", n.mode);
    status_hex_u64(&row, "pc", n.pc);
    status_hex_u64(&row, "context_pc", n.context_pc);
    status_hex_u64(&row, "type", n.type);
    status_hex64(&row, "entity", n.entity);
    status_uint(&row, "depth", n.depth);
    status_uint(&row, "ui", n.ui);
    status_uint(&row, "view", n.view);
    status_hex64(&row, "time", n.time);
    status_hex64(&row, "rng_before", n.rng_before);
    status_hex64(&row, "rng_after", n.rng_after);
    status_hex64(&row, "result", n.result);
    status_hex(&row, "reads", n.reads);
    status_hex(&row, "error", n.error);
    status_uint(&row, "complete", n.complete);
    status_hex64(&row, "script_hash", n.script_hash);
    status_text(&row, "script", n.script[0] ? n.script : "none");
    return status_end(&row);
}
