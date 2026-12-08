/* Pilot foot slots, part: the pilot chair of slots 2..N. */

/* ---- The pilot chair of slots 2..N ---- */

/* A small ship's pilot chair is ship state, moved by trigger events X4 posts to the ship at its own player's
 * sit-down (config, then activate) and stand-up (deactivate, already X4's own placement here). pfslot_chair
 * posts the sit-down's two events for slot k, in its scope, on every PC at the same tick. The first seat of a
 * session is instant, as at the game's start; later seats play. A joiner's rebuilt seats post nothing (its
 * save holds the chair's state). The instant flag comes from the replayed step only. The digest covers every
 * post. */
/* The chair's state: arming on the UI thread; per slot and the digest on the frame thread in slot k's
 * scope. */
static pchair_fns pchair_fn;
static pchair_slot pchairs[PILOT_SLOTS + 1];
static int pchair_armed, pchair_pins_checked,
        pchair_hold; /* pchair_failed: players/input/pilot_inputs.h (the stop reason) */
static uint64_t pchair_digest = PCHAIR_DOMAIN;
static const char *pchair_stage = "off", *pchair_why = "-";
static const struct {
    unsigned rva, size;
    const char *sha;
} pchair_pin_table[] = {
        {0x9a1830u, 0x73,
         "48338cd62fa0b31ee523158af6e9a833d89f8386a25beffcf47ee0eb9fafc8d4"}, /* the event's constructor */
        {0x717458u, 0x141,
         "b6d39dcba76f0afeec52d49c90baf0fd790bb0bbac51b25afb7868a497d82bf6"}, /* 7173f0's chair config and its two posts */
        {0x716c2eu, 0xae,
         "68f6a7c3b9e41cfa89532a5fc0326119bc8d8a1ee7d3bd5cba5ae80be606dab4"}, /* 716670's lookup, tag and 7173f0 call */
        {0x5a3e40u, 0xc1,
         "079531847363ec3d42ed46b7ec0b643b5c0ec1e85cd32fc91757db62782a9c28"}, /* the character's properties */
        {0x3148d0u, 0x160,
         "c53271af00f390f1223e9b691f028e4cb3c425c0a8a4950c1599577f47adc1b8"}, /* a trigger's id by its name */
        {0x99a3f0u, 0x327,
         "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"}, /* PostEvent */
        {0x14b7140u, 0x160,
         "2f92bf1bda4f4f9e7bfa7bdd22e5f146ef38f9bca8caa7cabfba71a89939e38e"}, /* SMem::Allocate */
        {0x7142f2u, 0x1e,
         "0e2925f9907678878c9093facb03a839daa50bcc970970af4686331ab843a5dd"}, /* the game's start seat: instant 1 */
        {0x7055eau, 0x1a,
         "84c01e697b334e4393034f7160f74f5a749bfc07d8699ab3ef1ac6f6dc2ea1e0"}}; /* the teleport's seat: instant 0 */
/* The engine's trigger table (16-byte entries {name, id}): the three ids used here, by name. */
static const struct {
    unsigned entry, name;
    int id;
    const char *text;
} pchair_triggers[] = {{0x22b8680u, 0x2a10e08u, PCHAIR_ACTIVATE, "activate_chair"},
                       {0x22b8730u, 0x2a10f10u, PCHAIR_CONFIG_DEFAULT, "chairconfig_default"},
                       {0x22b8870u, 0x2a11078u, PCHAIR_DEACTIVATE, "deactivate_chair"}};
static int pchair_fail(const char *why) {
    pchair_stage = "failed";
    if (!strcmp(pchair_why, "-")) {
        pchair_why = why;
    }
    pchair_failed = 1;
    pnat_async_fail(why);
    return 0; /* PCHAIR_STOP_REASON */
}
/* X4's chair config of a player's character: the character's own trigger, else chairconfig_default. */
static int pchair_config(unsigned char *player) {
    void *macro = NULL;
    unsigned char *character = NULL, *config = NULL;
    int id = PCHAIR_CONFIG_DEFAULT;
    memcpy(&macro, player + PCHAIR_MACRO, 8);
    character = pchair_fn.character(macro);
    if (character) {
        memcpy(&config, character + PCHAIR_CONFIG, 8);
    }
    if (config) {
        const unsigned char *name = config + PCHAIR_CONFIG_NAME;
        uint64_t length = 0, capacity = 0;
        const char *text = (const char *)name;
        memcpy(&length, name + 0x10, 8);
        memcpy(&capacity, name + 0x18, 8);
        if (capacity >= 0x10) {
            memcpy(&text, name, 8);
        }
        __attribute__((aligned(16))) struct {
            const char *text;
            uint64_t length;
        } view = {text, length};
        const int got = pchair_fn.trigger_id((uintptr_t)length, &view);
        if (got) {
            id = got;
        }
    }
    return id;
}
/* In slot k's scope, at the replay of a sit-down or a seat: X4's chair events for P_k's control position.
 * No tagged record, no name or no target: nothing, as stock. */
static int pfslot_chair(unsigned k, unsigned char instant) {
    pslot_slot *s = k >= 2 && k <= PILOT_SLOTS ? &pslots[k] : NULL;
    if (!pchair_armed) {
        return 1;
    }
    if (pchair_failed) {
        return 0;
    }
    if (!s || !s->player || pstk_scope_slot != k) {
        return pchair_fail("chair_scope");
    }
    pchair_slot *c = &pchairs[k];
    double now = 0;
    if (!pnat_fn.time(&now)) {
        return pchair_fail("chair_time");
    }
    void *out[2] = {NULL, NULL}, *name = NULL;
    unsigned char *record = NULL;
    int fault = 0, tagged = 0, config = PCHAIR_CONFIG_DEFAULT;
    uint64_t target = 0;
    __try {
        record = pfslot_seat_lookup(s, out);
        /* X4's sit-down asks for a target, a connection and a tagged record, then a target class and a
         * name. */
        int tag = 0;
        memcpy(&tag, X4B(pnat_base, PFSLOT_GETUP_TAG), 4);
        if (out[0] && out[1] && record && pfslot_fn.tag_has(record + PFSLOT_RECORD_TAGS, &tag) &&
            pfslot_is(out[0], PFSLOT_TARGET_CLASS, PCHAIR_TARGET_SLOT)) {
            memcpy(&name, record + PFSLOT_RECORD_NAME, 8);
            if (name) {
                tagged = 1;
                config = pchair_config(s->player);
                (void)read_local((unsigned char *)out[0] + 8, &target, 8);
                for (unsigned i = 0; i < 2 && !fault; i++) {
                    void *event = pchair_fn.allocate(PCHAIR_EVENT_SIZE, 0, 0, 0, 0x10);
                    if (!event) {
                        fault = 2;
                        break;
                    }
                    pchair_fn.event(event, i ? PCHAIR_ACTIVATE : config, name, instant, instant);
                    pchair_fn.post(out[0], event, now, 0);
                }
            }
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        return pchair_fail(fault == 2 ? "chair_allocate" : "chair_fault");
    }
    if (!tagged) {
        InterlockedIncrement64(&c->untagged);
        return 1;
    }
    InterlockedIncrement64(&c->posted);
    if (instant) {
        InterlockedIncrement64(&c->instant);
    }
    c->config = config;
    const uint64_t words[5] = {stats.issued, k, target, (uint64_t)(uint32_t)config, instant};
    for (unsigned i = 0; i < 5; i++) {
        for (unsigned b = 0; b < 8; b++) {
            pchair_digest ^= (unsigned char)(words[i] >> (8 * b));
            pchair_digest *= 0x100000001b3ULL;
        }
    }
    return 1;
}
/* pslot_seat_ship, in slot k's scope after the take: the slot's first seat of the session instant (the game's
 * start), every later one played (X4's teleports into a seat); a joiner's rebuilt seat posts nothing. */
static void pfslot_chair_seat(unsigned k) {
    if (!pchair_armed || k < 2 || k > PILOT_SLOTS) {
        return;
    }
    pchair_slot *c = &pchairs[k];
    const unsigned char instant = c->seats == 0;
    c->seats++;
    if (pchair_hold) {
        InterlockedIncrement64(&c->skipped);
        return;
    }
    (void)pfslot_chair(k, instant);
}
