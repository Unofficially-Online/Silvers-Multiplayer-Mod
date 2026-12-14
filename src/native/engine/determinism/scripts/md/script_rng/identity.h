/* Script RNG, part: who owns a scope (caches, AI contexts, MD cues). */

static void script_rng_cache_flush(void) {
    memset(script_rng_ai_cache, 0, sizeof(script_rng_ai_cache));
    memset(script_rng_saved_cache, 0, sizeof(script_rng_saved_cache));
    script_rng_cache_table = world_identities;
}
/* The caches belong to one identity table and to the UI thread. */
static int script_rng_cache_usable(void) {
    if (GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (script_rng_cache_table != world_identities) {
        script_rng_cache_flush();
    }
    return 1;
}
/* runtime -> portable key (world_identity_key) and its class. */
static uint64_t script_rng_saved_with(uint64_t runtime, unsigned *klass) {
    if (!runtime || !script_rng_cache_usable()) {
        return world_identity_key(runtime, klass);
    }
    script_rng_saved_entry *e = &script_rng_saved_cache[lockstep_mix(runtime) & (SCRIPT_RNG_SAVED_CACHE - 1)];
    uint64_t gen = world_identity_generation() + 1;
    if (e->runtime == runtime && (!e->gen || e->gen == gen)) {
        *klass = !e->gen ? WORLD_KEY_SAVED : e->saved ? WORLD_KEY_CREATED : WORLD_KEY_NONE;
        return e->saved;
    }
    uint64_t saved = world_identity_key(runtime, klass);
    if (*klass == WORLD_KEY_SAVED) {
        e->runtime = runtime;
        e->saved = saved;
        e->gen = 0;
    } else if (world_identity_sealed) {
        e->runtime = runtime;
        e->saved = saved;
        e->gen = gen;
    }
    return saved;
}
static uint64_t script_rng_saved(uint64_t runtime) {
    unsigned klass;
    return script_rng_saved_with(runtime, &klass);
}
/* Cheap native locator: entity kind and the process-local owner object. The
 * owner pointer only decides nesting; it never enters a key. */
static unsigned script_rng_locate(unsigned source, void *object, script_rng_identity *id, uintptr_t *record) {
    uintptr_t self = (uintptr_t)object, vtable = 0;
    *record = 0;
    if (!self) {
        return SR_UNREADABLE;
    }
    if (source == SR_EXEC || source == SR_RANGE) {
        unsigned char owner[16];
        uint32_t tag;
        uintptr_t value;
        if (!script_rng_read((unsigned char *)object + 0x38, owner, sizeof(owner))) {
            return SR_UNREADABLE;
        }
        memcpy(&tag, owner, 4);
        memcpy(&value, owner + 8, 8);
        if (tag == 0x66 && value >= SCRIPT_RNG_AI_VALUE) {
            id->kind = SCRIPT_RNG_AI;
            id->local = value - SCRIPT_RNG_AI_VALUE;
            return SR_OK;
        }
        if (tag == 0x5d && value >= SCRIPT_RNG_MD_VALUE) {
            id->kind = SCRIPT_RNG_MD;
            id->local = value - SCRIPT_RNG_MD_VALUE;
            return SR_OK;
        }
        return SR_FOREIGN;
    }
    *record = self + 0x18; /* ScriptEventHandler event record: keyword, then typed values. */
    if (source == SR_STACK) {
        if (!script_rng_read(object, &vtable, 8)) {
            return SR_UNREADABLE;
        }
        if (vtable != (uintptr_t)(X4P(SCRIPT_RNG_STACK_VT))) {
            return SR_FOREIGN;
        }
        if (!script_rng_read((unsigned char *)object + 0xc8, &id->local, 8) || !id->local) {
            return SR_UNREADABLE;
        }
        id->kind = SCRIPT_RNG_AI;
        return SR_OK;
    }
    id->kind = source >= SR_CUE ? SCRIPT_RNG_MD : SCRIPT_RNG_AI;
    id->local = self;
    return SR_OK;
}
static unsigned script_rng_ai(script_rng_identity *id) {
    uintptr_t context = id->local, vtable = 0, entity = 0, script = 0;
    uint64_t runtime = 0;
    unsigned char header[32];
    char text[96];
    if (!script_rng_read((void *)context, &vtable, 8)) {
        return SR_UNREADABLE;
    }
    if (vtable != (uintptr_t)(X4P(SCRIPT_RNG_AI_VT))) {
        return SR_FOREIGN;
    }
    if (!script_rng_read((void *)(context + 0x120), &entity, 8) || !entity ||
        !script_rng_read((void *)(entity + 8), &runtime, 8) || !runtime) {
        return SR_UNREADABLE;
    }
    int cache = script_rng_cache_usable() &&
                script_rng_read((void *)(context + SCRIPT_RNG_CONTEXT_SCRIPT), &script, 8) && script &&
                script_rng_read((void *)(script + 0x10), header, sizeof(header));
    script_rng_ai_entry *e = &script_rng_ai_cache[lockstep_mix(context) & (SCRIPT_RNG_AI_CACHE - 1)];
    uint64_t gen = world_identity_generation() + 1;
    if (cache && e->context == context && e->entity == entity && e->runtime == runtime &&
        e->script == script && (!e->gen || e->gen == gen) && !memcmp(e->header, header, sizeof(header))) {
        ++script_rng_ai_hits;
        id->script = e->hash;
        memcpy(id->name, e->name, sizeof(id->name));
        id->owner = e->owner;
        id->created = e->gen && e->owner;
        return id->owner ? SR_OK : SR_UNMAPPED;
    }
    ++script_rng_ai_misses;
    if (!(id->script = ai_script_with(script_rng_read, (void *)context, text))) {
        return SR_UNNAMED;
    }
    size_t n = strlen(text);
    if (n >= sizeof(id->name)) {
        n = sizeof(id->name) - 1;
    }
    memcpy(id->name, text, n);
    id->name[n] = 0;
    unsigned klass;
    id->owner =
            script_rng_saved_with(runtime, &klass); /* Missing map is unkeyed, never a runtime-ID fallback. */
    id->created = klass == WORLD_KEY_CREATED;
    if (cache && (id->owner || world_identity_sealed)) {
        e->context = context;
        e->entity = entity;
        e->runtime = runtime;
        e->script = script;
        e->owner = id->owner;
        e->hash = id->script;
        e->gen = klass == WORLD_KEY_SAVED ? 0 : gen;
        memcpy(e->header, header, sizeof(header));
        memcpy(e->name, id->name, sizeof(e->name));
    }
    return id->owner ? SR_OK : SR_UNMAPPED;
}
#include "determinism/scripts/md/cue_identity.h"
static unsigned script_rng_resolve(unsigned source, void *object, void *program, uint64_t begin, uint64_t end,
                                   unsigned mode, uintptr_t record, script_rng_identity *id) {
    if (!(script_rng_mask & id->kind)) {
        return SR_MASKED;
    }
    unsigned why = id->kind == SCRIPT_RNG_AI ? script_rng_ai(id) : script_rng_md(id);
    /* An unmapped AI owner is still named when an option rows or keys it. */
    if (why &&
        !(why == SR_UNMAPPED && (script_rng_options & (SCRIPT_RNG_OPT_NATURAL | SCRIPT_RNG_OPT_UNMAPPED)))) {
        return why;
    }
    uint64_t length = 0;
    if (source == SR_EXEC || source == SR_RANGE) {
        uintptr_t head[2], bounds[2];
        if (!script_rng_read((unsigned char *)object + 0x10, head, 16)) {
            return SR_UNREADABLE;
        }
        uintptr_t vector = source == SR_RANGE ? (uintptr_t)program : head[0];
        if (!vector || !script_rng_read((void *)vector, bounds, 16) || bounds[1] < bounds[0] ||
            ((bounds[1] - bounds[0]) & 7) || (bounds[1] - bounds[0]) / 8 > 1048576) {
            return SR_UNREADABLE;
        }
        length = (bounds[1] - bounds[0]) / 8;
        if (source == SR_EXEC) {
            if (head[1] > 1048576) {
                return SR_UNREADABLE;
            }
            id->detail = head[1];
        } else {
            id->detail = lockstep_mix(begin ^ lockstep_mix(end ^ lockstep_mix(mode)));
        }
    } else {
        unsigned char event[24];
        uint32_t keyword, tag;
        uint64_t payload;
        if (!script_rng_read((void *)record, event, sizeof(event))) {
            return SR_UNREADABLE;
        }
        memcpy(&keyword, event, 4);
        memcpy(&tag, event + 8, 4);
        memcpy(&payload, event + 16, 8);
        /* A component parameter contributes only its saved ID; unmapped stays 0. */
        uint64_t parameter = tag == 0xa ? script_rng_saved(payload) : 0;
        id->detail = lockstep_mix(((uint64_t)keyword << 32) ^ lockstep_mix(parameter));
    }
    id->program = length;
    id->stream = script_rng_stream(id->script, source, id->kind, length);
    return why;
}
