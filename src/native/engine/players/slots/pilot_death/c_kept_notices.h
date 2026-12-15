/* Pilot death, part: what a slot's ship did (X4's six notices that only its own player hears). */

/* ---- What a slot's ship did ---- */

/* Six notices post their event on the actor and again on the universe's player when it controls the actor:
 * the trigger of the kill, repair, collect and bomb missions. Outside every scope that is player 1. The
 * actor's post is answered: X4's post runs unchanged and, when the actor is slot k's ship, the event is
 * dispatched on P_k inside its scope. The repaired notice's post crosses a 16-byte block, so its event
 * constructor's call is answered instead.
 * Status: did=installed/sites/told, seen=kill:leak:powerup:ammo:defused:repaired, kill= and leak=
 *   installed/told. */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_KILL_ASK 0x9f9250u
#define PVEHK_KILL_ASK_SIZE 0x100u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_KILL_ASK_SHA "8658e6b8562c4baea792f82004644aa7434e561df2f80333ffa1d611705c38ed"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_EVENT_KILLED 0x2baadc8u
#define PVEHK_EVENT_LEAK 0x2ba65d0u
#define PVEHK_EVENT_POWERUP 0x2ac1668u
#define PVEHK_EVENT_AMMO 0x2ba9d98u
#define PVEHK_EVENT_REPAIRED 0x2ba6678u
#define PVEHK_EVENT_DEFUSED 0x2bab260u
#define PVEHK_REPAIRED_CTOR 0x9cfc70u
#define PVEHK_REPAIRED_CTOR_SIZE 0x40u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_REPAIRED_CTOR_SHA "eff31ea1abc2056f615b0a8cd5857451db5fde1254bce8359d9deca8db216734"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: notices.rs (the kinds) and notice_sites.rs (the table) */
enum {
    PVEHK_DID_KILL = 0,
    PVEHK_DID_LEAK,
    PVEHK_DID_POWERUP,
    PVEHK_DID_AMMO,
    PVEHK_DID_DEFUSED,
    PVEHK_DID_REPAIRED,
    PVEHK_DID_SITES
};
static pvehk_did_site pvehk_did_sites[PVEHK_DID_SITES] = {
        [PVEHK_DID_KILL] = {0x3e5563u,
                            PVEHK_EVENT_POST_NOW,
                            0x3e5560u,
                            0x200u,
                            PVEHK_EVENT_KILLED,
                            0x28u,
                            "abfbe982a41f6af4bd4e6b5fe7628bd8ac1a446479211178c24752f1cc7a1ab2",
                            0,
                            {0},
                            0,
                            0},
        [PVEHK_DID_LEAK] = {0x651249u,
                            PVEHK_EVENT_POST_NOW,
                            0x651200u,
                            0x220u,
                            PVEHK_EVENT_LEAK,
                            0x28u,
                            "e47b2103857684f9d8b6fb5eede8aff7bd159cc515924466edf071e4f24aa10d",
                            0,
                            {0},
                            0,
                            0},
        [PVEHK_DID_POWERUP] = {0x3cc565u,
                               PVEHK_EVENT_POST_NOW,
                               0x3cc500u,
                               0x240u,
                               PVEHK_EVENT_POWERUP,
                               0x18u,
                               "e8d8a38ea129bbe7be8eb3a79fe644159b2dd77379f0d744ec8bd02ce88c41bf",
                               0,
                               {0},
                               0,
                               0},
        [PVEHK_DID_AMMO] = {0x3cd1b0u,
                            PVEHK_EVENT_POST_NOW,
                            0x3cd150u,
                            0x260u,
                            PVEHK_EVENT_AMMO,
                            0x28u,
                            "417a8accead609baa50b184fbeb8a5e94ceefc95af5896476e1a8fb9309a96f8",
                            0,
                            {0},
                            0,
                            0},
        [PVEHK_DID_DEFUSED] = {0x8468e1u,
                               PVEHK_EVENT_POST_NOW,
                               0x846880u,
                               0x2a0u,
                               PVEHK_EVENT_DEFUSED,
                               0x20u,
                               "79db70aa9d92b41e6b26addb92d2e0a526e8572d56e6c17ae55e715085c9877b",
                               0,
                               {0},
                               0,
                               0},
        [PVEHK_DID_REPAIRED] = {0x518158u,
                                PVEHK_REPAIRED_CTOR,
                                0x518100u,
                                0x280u,
                                PVEHK_EVENT_REPAIRED,
                                0x28u,
                                "cee9e10334bbbcff93e5bbc93f0a311acf88b620f57530b4eac0c52f407ee3fe",
                                0,
                                {0},
                                0,
                                0},
};
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (notices.rs) */
/* The slot whose ship the actor is (0: none, or player 1's, which X4 tells itself); the event goes out. */
static unsigned pvehk_did(unsigned which, unsigned char *actor, uint64_t first, uint64_t second) {
    double now = 0;
    if (which >= PVEHK_DID_SITES || !actor || (!pvehk_events_more && !pvehk_event_test)) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (!pslots[k].seated || !pslots[k].player || pslots[k].ship != actor) {
            continue;
        }
        if (!pvehk_event_test && (!pnat_fn.time || !pnat_fn.time(&now))) {
            return 0;
        }
        InterlockedIncrement64(&pvehk_did_sites[which].told);
        pvehk_event_now(k, pvehk_did_sites[which].vtable, pvehk_did_sites[which].size, first, second, now);
        return k;
    }
    return 0;
}
static unsigned pvehk_killed(unsigned char *killer, uint64_t killed_id, unsigned method) {
    return killed_id ? pvehk_did(PVEHK_DID_KILL, killer, method, killed_id) : 0;
}
/* The leak's parent may be none (X4 writes 0 then); it goes out as X4 wrote it. */
static unsigned pvehk_leak_repaired(unsigned char *repairer, uint64_t leak_id, uint64_t parent_id) {
    return leak_id ? pvehk_did(PVEHK_DID_LEAK, repairer, leak_id, parent_id) : 0;
}
/* The fields of an event X4 built, by its vtable: which notice it is, or PVEHK_DID_SITES. */
static unsigned pvehk_did_read(const unsigned char *event, uint64_t *first, uint64_t *second) {
    void *vtable = NULL;
    *first = 0;
    *second = 0;
    if (!event || !read_local(event, &vtable, 8)) {
        return PVEHK_DID_SITES;
    }
    for (unsigned i = 0; i < PVEHK_DID_SITES; i++) {
        if (vtable != (void *)(X4B(pnat_base, pvehk_did_sites[i].vtable))) {
            continue;
        }
        if (pvehk_did_sites[i].size >= 0x20u && !read_local(event + 0x18, first, 8)) {
            return PVEHK_DID_SITES;
        }
        if (pvehk_did_sites[i].size >= 0x28u && !read_local(event + 0x20, second, 8)) {
            return PVEHK_DID_SITES;
        }
        return i;
    }
    return PVEHK_DID_SITES;
}
/* The actor's post. The fields are read before it: an event dispatched at once may be gone after it. */
static uintptr_t pvehk_did_post(unsigned char *actor, unsigned char *event, double time,
                                unsigned char immediate) {
    uint64_t first = 0, second = 0;
    const unsigned which =
            actor && !pstk_scope_slot ? pvehk_did_read(event, &first, &second) : PVEHK_DID_SITES;
    const uintptr_t answer = ((uintptr_t (*)(void *, void *, double, unsigned char))(
            void *)(X4B(pnat_base, PVEHK_EVENT_POST_NOW)))(actor, event, time, immediate);
    if (which < PVEHK_DID_SITES) {
        InterlockedIncrement64(&pvehk_did_sites[which].seen);
    }
    if (which == PVEHK_DID_KILL) {
        (void)pvehk_killed(actor, second, (unsigned)first);
    } else if (which == PVEHK_DID_LEAK) {
        (void)pvehk_leak_repaired(actor, first, second);
    } else if (which < PVEHK_DID_SITES) {
        (void)pvehk_did(which, actor, first, second);
    }
    return answer;
}
/* The repaired notice: the constructor of the actor's event, with the actor from the stub. */
static void *pvehk_did_ctor(unsigned char *event, void *repaired, void *other, unsigned char *actor) {
    void *made = ((void *(*)(void *, void *, void *))(void *)(X4B(pnat_base, PVEHK_REPAIRED_CTOR)))(
            event, repaired, other);
    uint64_t first = 0, second = 0;
    InterlockedIncrement64(&pvehk_did_sites[PVEHK_DID_REPAIRED].seen);
    if (actor && !pstk_scope_slot && pvehk_did_read(event, &first, &second) == PVEHK_DID_REPAIRED && first) {
        (void)pvehk_did(PVEHK_DID_REPAIRED, actor, first, second);
    }
    return made;
}
static void pvehk_did_install(void) {
    static const unsigned char head[3] = {0x49, 0x89, 0xd9}; /* mov r9,rbx: the repaired notice's actor */
    if (!pslot_page || !pvehk_events_more ||
        !hash_ok(X4B(pnat_base, PVEHK_KILL_ASK), PVEHK_KILL_ASK_SIZE, PVEHK_KILL_ASK_SHA)) {
        return;
    }
    for (unsigned i = 0; i < PVEHK_DID_SITES; i++) {
        pvehk_did_site *d = &pvehk_did_sites[i];
        if (d->installed || !hash_ok(X4B(pnat_base, d->block), 0x100u, d->sha)) {
            continue;
        }
        if (i != PVEHK_DID_REPAIRED) {
            if (pres_site_install(d->site, d->target, d->stub, (void *)pvehk_did_post, d->patched)) {
                d->installed = 1;
            }
            continue;
        }
        if (!hash_ok(X4B(pnat_base, PVEHK_REPAIRED_CTOR), PVEHK_REPAIRED_CTOR_SIZE,
                     PVEHK_REPAIRED_CTOR_SHA)) {
            continue;
        }
        DWORD old, ignored;
        int32_t rel =
                (int32_t)((intptr_t)(X4B(pnat_base, d->target)) - (intptr_t)(X4B(pnat_base, d->site) + 5));
        unsigned char original[5] = {0xe8, 0, 0, 0, 0};
        memcpy(original + 1, &rel, 4);
        if (memcmp(X4B(pnat_base, d->site), original, 5) ||
            !VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
            continue;
        }
        memcpy(pslot_page + d->stub, head, sizeof(head));
        pview_abs_jump(pslot_page + d->stub + sizeof(head), (void *)pvehk_did_ctor);
        if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
            continue;
        }
        FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
        rel = (int32_t)((intptr_t)(pslot_page + d->stub) - (intptr_t)(X4B(pnat_base, d->site) + 5));
        d->patched[0] = 0xe8;
        memcpy(d->patched + 1, &rel, 4);
        if (pview_cas(d->site, original, d->patched, 5)) {
            d->installed = 1;
        }
    }
}
static void pvehk_did_restore(void) {
    for (unsigned i = 0; i < PVEHK_DID_SITES; i++) {
        pvehk_did_site *d = &pvehk_did_sites[i];
        if (d->installed && pres_site_uninstall(d->site, d->target, d->patched)) {
            d->installed = 0;
        }
    }
}
static int pvehk_did_installed(void) {
    int n = 0;
    for (unsigned i = 0; i < PVEHK_DID_SITES; i++) {
        n += pvehk_did_sites[i].installed != 0;
    }
    return n;
}
static long long pvehk_did_told(void) {
    long long n = 0;
    for (unsigned i = 0; i < PVEHK_DID_SITES; i++) {
        n += (long long)pvehk_did_sites[i].told;
    }
    return n;
}
static int pvehk_did_seen(char *out, size_t capacity) { /* kill:leak:powerup:ammo:defused:repaired */
    int n = 0;
    for (unsigned i = 0; i < PVEHK_DID_SITES && n >= 0 && (size_t)n < capacity; i++) {
        n += snprintf(out + n, capacity - (size_t)n, "%s%lld", i ? ":" : "",
                      (long long)pvehk_did_sites[i].seen);
    }
    return n;
}
#endif
