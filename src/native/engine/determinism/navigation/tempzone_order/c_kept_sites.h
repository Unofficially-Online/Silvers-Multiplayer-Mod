/* Tempzone order, kept C until a later part: X4's sites and calls (FindZoneAt, IsClass, the pins, the
 * entry word, the original through the thunk, the release, the request site, the record's platform calls,
 * the job context). Included by the C module (tempzone_order.h) and by the Rust shell (rust.h). */

/* ---- X4 sites and calls (Windows; the Linux gate brings its own) ---- */

#ifndef TZ_OWN_PLATFORM
static tz_zone_at_fn tz_zone_at(void) {
    if (tz_zone_at_override) {
        return tz_zone_at_override;
    }
    return (tz_zone_at_fn)(X4P(TZ_ZONE_AT));
}
static int tz_is_class(unsigned char *component, unsigned klass) {
    typedef unsigned char (*tz_class_fn)(void *component, unsigned klass);
    void **vtable = *(void ***)component;
    tz_class_fn is_class = (tz_class_fn)vtable[TZ_CLASS_SLOT / sizeof(void *)];
    return is_class(component, klass) != 0;
}
static int tz_live_pins(void) {
    return hash_ok(X4P(TZ_ZONE_AT), TZ_ZONE_AT_SIZE, TZ_ZONE_AT_SHA);
}
static void tz_live_reset(void) {
    tz_live = 0;
    tz_live_checks = 0;
    tz_live_covered = 0;
    tz_live_kinds = 0;
    tz_live_early = 0;
}
#else
/* The Linux gate maps neither FindZoneAt nor IsClass: 'live' stays off there (no gate.tempzone_live). */
static tz_zone_at_fn tz_zone_at(void) {
    return tz_zone_at_override;
}
static int tz_is_class(unsigned char *component, unsigned klass) {
    (void)component;
    (void)klass;
    return 0;
}
#endif
#ifndef TZ_OWN_PLATFORM
static int tz_pins(int whole) {
    return (whole ? hash_ok(X4P(TZ_FIND), TZ_FIND_SIZE, TZ_FIND_SHA)
                  : hash_ok(X4P(TZ_FIND) + 5, TZ_FIND_SIZE - 5, TZ_FIND_TAIL_SHA)) &&
           hash_ok(X4P(TZ_LOOKUP), TZ_LOOKUP_SIZE, TZ_LOOKUP_SHA) &&
           hash_ok(X4P(TZ_CREATE), TZ_CREATE_SIZE, TZ_CREATE_SHA) &&
           hash_ok(X4P(TZ_ACTIVE), TZ_ACTIVE_SIZE, TZ_ACTIVE_SHA) &&
           hash_ok(X4P(TZ_RELEASE), TZ_RELEASE_SIZE, TZ_RELEASE_SHA) &&
           hash_ok(X4P(TZ_PATH_BLOCK), TZ_PATH_BLOCK_SIZE, TZ_PATH_BLOCK_SHA) &&
           hash_ok(X4P(TZ_SWITCH_BLOCK), TZ_SWITCH_BLOCK_SIZE, TZ_SWITCH_BLOCK_SHA) &&
           hash_ok(X4P(TZ_CLEAR_BLOCK), TZ_CLEAR_BLOCK_SIZE, TZ_CLEAR_BLOCK_SHA);
}
static int tz_owned(void) {
    return !tz_installed || *(volatile uint64_t *)(X4P(TZ_FIND)) == tz_patched_word;
}
static tz_find_fn tz_original(void) {
    return tz_original_override ? tz_original_override : (tz_find_fn)(thunk + TZ_THUNK);
}
static void tz_release_ref(int64_t *ref) {
    if (tz_release_override) {
        tz_release_override(ref);
    } else {
        ((tz_release_fn)(X4P(TZ_RELEASE)))(ref);
    }
}
#else
static tz_find_fn tz_original(void);
static void tz_release_ref(int64_t *ref);
#endif
#ifndef TZ_OWN_PLATFORM
static uint32_t tz_site(uintptr_t ret) {
    return ret >= (uintptr_t)image && X4R(ret) < 0x6fa9000u ? (uint32_t)(X4R(ret)) : 0xffffffffu;
}
#else
static uint32_t tz_site(uintptr_t ret);
#endif
#ifndef TZ_OWN_PLATFORM
/* determinism/physics/mass_traffic.h: 1 synced (the MoveWorker parked), 2 timeout. */
static int mt_region_synced_now(void);
static void mt_record_wait_stats(LONG64 *waits, LONG64 *max_us);
static int tz_record_platform_synced(void) {
    return mt_region_synced_now();
}
static void tz_record_platform_waits(LONG64 *waits, LONG64 *max_us) {
    mt_record_wait_stats(waits, max_us);
}
static tz_create_fn tz_record_platform_create(void) {
    return (tz_create_fn)(X4P(TZ_CREATE));
}
/* FindZoneAt pinned (the creator, IsClass's caller and the rest are tz_pins'). */
static int tz_record_platform_ready(void) {
    return tz_live_pins();
}
/* The image return addresses on this thread's stack (who asked outside the synced pass). */
static unsigned tz_record_platform_stack(uint32_t *out, unsigned n) {
    void *frames[48];
    unsigned got = RtlCaptureStackBackTrace(1, 48, frames, NULL), k = 0;
    for (unsigned i = 0; i < got && k < n; i++) {
        const uintptr_t at = (uintptr_t)frames[i];
        if (at >= (uintptr_t)image && X4R(at) < 0x6fa9000u) {
            out[k++] = (uint32_t)X4R(at);
        }
    }
    return k;
}
#else
static int tz_record_platform_synced(void);
static void tz_record_platform_waits(LONG64 *waits, LONG64 *max_us);
static tz_create_fn tz_record_platform_create(void);
static int tz_record_platform_ready(void);
static unsigned tz_record_platform_stack(uint32_t *out, unsigned n);
#endif
#ifndef TZ_OWN_PLATFORM
/* The job context for the call: TLS game time 0, the keyed word; leave restores both. */
static void tz_context_enter(tz_context_t *s, unsigned char *tls, uint64_t seed) {
    const uint64_t zero = 0;
    s->tls = tls;
    s->seed = s->exit = seed;
    s->time = s->word = 0;
    if (tls) {
        memcpy(&s->time, tls + X4_OFF_THREAD_STATE_GAME_TIME, 8);
        memcpy(&s->word, tls + X4_OFF_THREAD_STATE_RNG_STATE, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &zero, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_RNG_STATE, &seed, 8);
    }
}
static void tz_context_leave(tz_context_t *s) {
    if (s->tls) {
        memcpy(&s->exit, s->tls + X4_OFF_THREAD_STATE_RNG_STATE, 8);
        memcpy(s->tls + X4_OFF_THREAD_STATE_GAME_TIME, &s->time, 8);
        memcpy(s->tls + X4_OFF_THREAD_STATE_RNG_STATE, &s->word, 8);
    }
}
#else
static void tz_context_enter(tz_context_t *s, unsigned char *tls, uint64_t seed);
static void tz_context_leave(tz_context_t *s);
#endif
