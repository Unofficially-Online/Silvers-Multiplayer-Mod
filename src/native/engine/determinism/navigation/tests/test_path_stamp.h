/* native_gate_path_stamp (determinism/navigation/path_stamp.h), synthetic: two equal worlds of ships whose
 * read banks hold a pending transition, a waypoint time, an untold arrival or nothing, over many steps with
 * members, links, banks and early readers changing. World 0 takes the walk (path_det_refresh_frame), world 1
 * the list, the plain stamps and the rest. The stand-in refresh makes X4's tests and stores and logs each
 * event it would post: both worlds must post the same events in the same order and end with the same
 * controllers, banks, counters and hashes, and no plain stamp may cost a call. Also the check mode (silent on
 * a right list, loud on each kind of change), the wait, and the pass's signal. No X4 code runs. */
#define TPST_SHIPS 40
typedef struct {
    test_pd_ship ships[TPST_SHIPS];
    unsigned char entries[TPST_SHIPS][32], manager[0x220], batches[3][0x20], sentinels[3][0x18], tls[0x400];
    int list[TPST_SHIPS];
    struct {
        uint64_t id;
        unsigned kind;
        double time;
    } log[TPST_SHIPS * 3];
    unsigned logged, calls;
} tpst_world;
static tpst_world *tpst_w[2], *tpst_at;
static double tpst_now;
static uint32_t tpst_bank;
static void tpst_sync(void) {
    memcpy(tpst_at->tls + 0x328, tpst_at->tls + 0x300, 8);
    memcpy(tpst_at->tls + 0x300, &tpst_now, 8);
}
static void tpst_post(uint64_t id, unsigned kind, double time) {
    assert(tpst_at->logged < TPST_SHIPS * 3);
    tpst_at->log[tpst_at->logged].id = id;
    tpst_at->log[tpst_at->logged].kind = kind;
    tpst_at->log[tpst_at->logged++].time = time;
}
/* 0xea2a20's tests, stores and posts. */
static void tpst_refresh(void *controller) {
    unsigned char *c = controller, *s = *(unsigned char **)(c + 0x30) + tpst_bank * 0x1a0u,
                  *e = *(unsigned char **)(c + 0x50) + tpst_bank * 16u;
    double now, held, eta;
    const uint64_t id = *(uint64_t *)(*(unsigned char **)(c + 0x28) + 8);
    uint64_t pending;
    ++tpst_at->calls;
    memcpy(&now, tpst_at->tls + 0x300, 8);
    memcpy(&held, c + 0xc0, 8);
    if (!(now > held) || *(uint32_t *)(c + 0xc8) == tpst_bank) {
        return;
    }
    memcpy(c + 0xc0, &now, 8);
    *(uint32_t *)(c + 0xc8) = tpst_bank;
    memcpy(&pending, e, 8);
    if (pending) {
        tpst_post(id, 1, now);
    }
    memset(e, 0, 8);
    memcpy(&eta, s + 0x150, 8);
    if (!(-0.9999 >= eta)) {
        tpst_post(id, 2, now);
        eta = -1.0;
        memcpy(s + 0x150, &eta, 8);
    }
    if (s[0x159] && !s[0x15a]) {
        tpst_post(id, 3, now);
        s[0x15a] = 1;
    }
}
static void tpst_link(tpst_world *w) {
    unsigned char *prev[3];
    uint64_t count[3] = {0};
    for (unsigned l = 0; l < 3; l++) {
        prev[l] = w->sentinels[l];
    }
    for (unsigned i = 0; i < TPST_SHIPS; i++) {
        const int l = w->list[i];
        if (l < 0) {
            continue;
        }
        *(unsigned char **)(prev[l] + 8) = w->ships[i].node;
        prev[l] = w->ships[i].node;
        ++count[l];
    }
    for (unsigned l = 0; l < 3; l++) {
        *(unsigned char **)(prev[l] + 8) = w->sentinels[l];
        memset(w->batches[l], 0, 0x20);
        *(uint64_t *)(w->batches[l] + 8) = count[l];
        *(unsigned char **)(w->batches[l] + 0x10) = w->sentinels[l];
        *(unsigned char **)(w->batches[l] + 0x18) = *(unsigned char **)(w->sentinels[l] + 8);
    }
    *(unsigned char **)(w->manager + 0x180) = w->batches[0];
    *(unsigned char **)(w->manager + 0x188) = w->batches[0] + 0x40;
    *(unsigned char **)(w->manager + 0x198) = w->batches[2];
    *(unsigned char **)(w->manager + 0x1a0) = w->batches[2] + 0x20;
}
static void tpst_build(tpst_world *w) {
    memset(w, 0, sizeof(*w));
    for (unsigned i = 0; i < TPST_SHIPS; i++) {
        test_pd_link(&w->ships[i], 0xd1000 + i * 5, NULL, NULL);
        *(unsigned char **)(w->ships[i].controller + 0x50) = w->entries[i];
        const double none = -1.0;
        for (unsigned b = 0; b < 2; b++) {
            memcpy(w->ships[i].agent + 0xad0 + b * 0x1a0 + 0x150, &none, 8);
        }
        w->list[i] = (int)(i % 3);
    }
    tpst_link(w);
}
static uint64_t tpst_x;
static unsigned tpst_draw(unsigned n) {
    tpst_x ^= tpst_x << 13;
    tpst_x ^= tpst_x >> 7;
    tpst_x ^= tpst_x << 17;
    return (unsigned)(tpst_x >> 33) % n;
}
/* One step's changes, the same in both worlds (the seed is). */
static void tpst_mutate(tpst_world *w, unsigned step) {
    tpst_x = 0x9e3779b97f4a7c15ULL * (step + 1);
    for (unsigned i = 0; i < TPST_SHIPS; i++) {
        test_pd_ship *s = &w->ships[i];
        unsigned char *bank = s->agent + 0xad0 + tpst_bank * 0x1a0u;
        const double soon = tpst_draw(3) ? 12.5 : -0.9999, odd = NAN;
        const uint64_t target = 77;
        switch (tpst_draw(64)) {
            case 0:
                memcpy(w->entries[i] + tpst_bank * 16u, &target, 8);
                break;
            case 1:
                memcpy(bank + 0x150, &soon, 8);
                break;
            case 2:
                bank[0x159] = 1;
                bank[0x15a] = 0;
                break;
            case 3:
                bank[0x159] = 1;
                bank[0x15a] = 1;
                break;
            case 4:
                memcpy(bank + 0x150, &odd, 8);
                break;
            case 5:
                *(uint32_t *)(s->controller + 0xc8) = tpst_bank;
                break; /* read before the walk */
            case 6: {
                const double later = tpst_now + 0.1;
                memcpy(s->controller + 0xc0, &later, 8);
                break;
            } /* not due */
            case 7:
                if (!(step % 5)) {
                    w->list[i] = (int)tpst_draw(4) - 1;
                }
                break; /* another batch, or none */
            case 8:
                memcpy(w->entries[i] + (1u - tpst_bank) * 16u, &target, 8);
                (s->agent + 0xad0 + (1u - tpst_bank) * 0x1a0u)[0x159] = 1;
                break; /* the other bank */
            case 9:
                *(uint32_t *)(s->controller + 0xc8) = 2;
                break;
            default:
                break;
        }
        if (step % 11 == 3 && i == 7) {
            *(unsigned char **)s->controller = X4P(0x2c39500); /* not walked */
        }
        if (step % 11 == 6 && i == 7) {
            *(unsigned char **)s->controller = X4P(PATH_DET_NAV_VTABLE);
        }
    }
    tpst_link(w);
}
typedef struct {
    uint64_t stamped, current, stale, skipped, restamped, frames, order, stamps, walk, unmapped, players;
    unsigned count, bank;
} tpst_counts;
static void tpst_zero(void) {
    path_det_stamped = path_det_current = path_det_stale = path_det_skipped = path_det_restamped =
            path_det_frames = path_det_unmapped = path_det_players_total = 0;
}
static tpst_counts tpst_take(void) {
    tpst_counts k;
    memset(&k, 0, sizeof(k));
    k.stamped = path_det_stamped;
    k.current = path_det_current;
    k.stale = path_det_stale;
    k.skipped = path_det_skipped;
    k.restamped = path_det_restamped;
    k.frames = path_det_frames;
    k.order = path_det_order_hash;
    k.stamps = path_det_stamp_hash;
    k.walk = path_det_walk_hash;
    k.unmapped = path_det_unmapped;
    k.players = path_det_players_total;
    k.count = path_det_last_count;
    k.bank = path_det_last_bank;
    return k;
}
static DWORD WINAPI tpst_signal(void *arg) {
    Sleep(5);
    SetEvent(ppar_lists_event);
    Sleep(20);
    ReleaseSemaphore((HANDLE)arg, 1, NULL);
    return 0;
}
static void test_path_stamp(void) {
    world_identity_entry *identities = calloc(WORLD_IDENTITY_CAPACITY, sizeof(*identities)),
                         *prior = world_identities;
    const LONG64 prior_count = world_identity_count;
    const LONG prior_sealed = world_identity_sealed, prior_restamp = path_det_restamp;
    const unsigned prior_mask = path_det_mask, prior_batches = ppar_pass_batches;
    const int prior_active = stats.active;
    assert(identities);
    world_identities = identities;
    world_identity_count = 0;
    world_identity_sealed = 0;
    const uint64_t first_runtime = 0xd1000, first_saved = 0x90000;
    for (unsigned i = 0; i < TPST_SHIPS; i++) {
        if (i % 9) {
            assert(world_identity_record(first_runtime + i * 5, first_saved + (i * 17) % TPST_SHIPS));
        }
    }
#if defined(X4MP_RUST_WORLD_IDENTITY) && defined(X4MP_RUST_PATH_DETERMINISM)
    {
        const uint64_t issued = stats.issued;
        const LONG64 epoch = world_id_epoch;
        char row[3200];
        for (unsigned mode = 2; mode; --mode) {
            assert(SetEnvironmentVariableA("X4MP_ID_STEP", mode == 1 ? "1" : "2"));
            world_identity_sealed = 0;
            world_identity_seal();
            uint32_t r = 55;
            for (unsigned j = 0; j < 4096; ++j) {
                r = r * 1664525u + 1013904223u;
                unsigned i = j < 2 ? j : r % TPST_SHIPS;
                uint64_t key = first_runtime + i * 5;
                uint64_t expected = i % 9 ? first_saved + (i * 17) % TPST_SHIPS : 0;
                stats.issued = j / 64;
                assert(world_identity_lookup(key) == expected && world_identity_lookup(key) == expected);
                assert(!world_identity_lookup(key + (UINT64_C(1) << 40)));
                assert(world_identity_lookup(key) == expected);
            }
            assert(path_det_status(row, sizeof(row)) && strstr(row, "memo_mismatch=0") &&
                   !strstr(row, "memo_hits=0"));
            assert((strstr(row, "memo_saved=0") != NULL) == (mode == 2));
        }
        assert(SetEnvironmentVariableA("X4MP_ID_STEP", "0"));
        world_identity_sealed = 0;
        world_identity_seal();
        world_identity_sealed = 0;
        world_id_epoch = epoch;
        stats.issued = issued;
        printf("world identity step memo, misses, hits, collisions and reseal PASS\n");
    }
#endif
    for (unsigned k = 0; k < 2; k++) {
        tpst_w[k] = calloc(1, sizeof(tpst_world));
        assert(tpst_w[k]);
    }
    pstamp_limit = -0.9999;
    ppar_pass_batches = 0;
    path_det_seq_valid = path_det_items_valid = 0;
    uint64_t events = 0, plain = 0, late = 0;
    for (unsigned restamp = 0; restamp < 2; restamp++) {
#ifdef X4MP_RUST_PATH_STAMP
        pstamp_steps = 0;
        assert(SetEnvironmentVariableA("X4MP_PLAIN_STAMPS", restamp ? "1" : "2"));
#endif
        path_det_restamp = (LONG)restamp;
        tpst_now = 1.0;
        tpst_bank = 0;
        for (unsigned k = 0; k < 2; k++) {
            tpst_build(tpst_w[k]);
        }
        tpst_counts total[2];
        memset(total, 0, sizeof(total));
        for (unsigned step = 0; step < 300; step++) {
            const double before = tpst_now;
            tpst_now += 1.0 / 30.0;
            tpst_bank ^= 1u;
            for (unsigned k = 0; k < 2; k++) {
                tpst_at = tpst_w[k];
                tpst_mutate(tpst_at, step);
                tpst_at->logged = tpst_at->calls = 0;
                memcpy(tpst_at->tls + 0x300, &before, 8);
                tpst_zero();
                if (!k) {
                    assert(path_det_refresh_frame(tpst_refresh, tpst_sync, tpst_at->manager, tpst_at->tls,
                                                  X4P(PATH_DET_NAV_VTABLE), &tpst_bank));
                } else {
                    const uint64_t steps = pstamp_steps, unexpected = pstamp_unexpected,
                                   plain_before = pstamp_plain_sum;
                    pstamp_before_release();
                    pstamp_list(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE));
                    assert(pstamp_listed && pstamp_identities_same());
                    assert(pstamp_plain(tpst_sync, tpst_at->tls, &tpst_bank, 0) && !tpst_at->calls &&
                           !tpst_at->logged);
                    assert(!memcmp(tpst_at->tls + 0x300, &before, 8));
                    assert(pstamp_rest(tpst_refresh, tpst_sync, tpst_at->tls) &&
                           tpst_at->calls == pstamp_late_count && !memcmp(tpst_at->tls + 0x300, &before, 8));
                    assert(pstamp_steps == steps + 1 && pstamp_unexpected == unexpected &&
                           !strcmp(path_det_stage, "done"));
                    plain += pstamp_plain_sum - plain_before;
                    late += pstamp_late_count;
                }
                total[k] = tpst_take();
            }
            assert(!memcmp(&total[0], &total[1], sizeof(total[0])));
            assert(tpst_w[0]->logged == tpst_w[1]->logged &&
                   !memcmp(tpst_w[0]->log, tpst_w[1]->log, sizeof(tpst_w[0]->log[0]) * tpst_w[0]->logged));
            events += tpst_w[0]->logged;
            for (unsigned i = 0; i < TPST_SHIPS; i++) {
                assert(!memcmp(tpst_w[0]->ships[i].controller + 0xc0, tpst_w[1]->ships[i].controller + 0xc0,
                               12));
                assert(!memcmp(tpst_w[0]->ships[i].agent + 0xad0, tpst_w[1]->ships[i].agent + 0xad0, 0x340) &&
                       !memcmp(tpst_w[0]->entries[i], tpst_w[1]->entries[i], 32));
            }
        }
#ifdef X4MP_RUST_PATH_STAMP
        char direct[1024];
        assert(pstamp_status(direct, sizeof(direct)) && strstr(direct, "stamp_mismatch=0") &&
               strstr(direct, restamp ? "stamp_direct=1" : "stamp_direct=2") &&
               !strstr(direct, "stamp_calls=0"));
        assert(SetEnvironmentVariableA("X4MP_PLAIN_STAMPS", "0"));
#endif
    }
    assert(events > 500 && plain > 5 * late && late > 500); /* the steps held every kind */
    /* Time that stands still: the plain stamps refuse (the whole walk then refuses as ever); nothing is stored. */
    tpst_at = tpst_w[1];
    pstamp_list(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE));
    memcpy(tpst_at->tls + 0x300, &tpst_now, 8);
    const uint64_t steps = pstamp_steps;
    assert(!pstamp_plain(tpst_sync, tpst_at->tls, &tpst_bank, 0) && pstamp_steps == steps);
    /* A list that is not used gives its counts back; an identity recorded since makes it stale. */
    const uint64_t unmapped = path_det_unmapped;
    pstamp_drop();
    pstamp_list(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE));
    assert(path_det_unmapped >= unmapped && pstamp_identities_same());
    assert(world_identity_record(0xd1fff, 0x9ffff) && !pstamp_identities_same());
    pstamp_drop();
    assert(!pstamp_listed && path_det_unmapped == pstamp_unmapped_before);
    /* A ring the count does not close: no list. */
    ++*(uint64_t *)(tpst_at->batches[1] + 8);
    pstamp_list(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE));
    assert(!pstamp_listed);
    --*(uint64_t *)(tpst_at->batches[1] + 8);
    /* The cursor the pass leaves is the one the walk's hash covers: the list made during the pass (cursor still old) hashes
     * as the walk after it does. */
    unsigned char *batch = tpst_at->batches[0], *old = *(unsigned char **)(batch + 0x18),
                  *moved = *(unsigned char **)(old + 8);
    ppar_jobs[0].batch = batch;
    ppar_jobs[0].cursor_after = moved;
    ppar_pass_batches = 1;
    pstamp_list(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE));
    assert(pstamp_listed);
    const uint64_t during = path_det_walk_hash;
    pstamp_drop();
    ppar_pass_batches = 0;
    pstamp_list(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE));
    assert(path_det_walk_hash != during);
    pstamp_drop();
    *(unsigned char **)(batch + 0x18) = moved;
    pstamp_list(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE));
    assert(path_det_walk_hash == during);
    pstamp_drop();
    /* 'check': the recorded kinds against the walk's refreshes: equal; then one change of each sort between the two. */
    pstamp_check_original = tpst_refresh;
    for (unsigned how = 0; how < 4; how++) {
        const double before = tpst_now;
        tpst_now += 1.0;
        tpst_bank ^= 1u; /* past every stamp */
        for (unsigned i = 0; i < TPST_SHIPS; i++) {
            test_pd_ship *s = &tpst_at->ships[i];
            const double none = -1.0, loaded = 1.0;
            memset(tpst_at->entries[i], 0, 32);
            *(unsigned char **)s->controller = X4P(PATH_DET_NAV_VTABLE);
            for (unsigned b = 0; b < 2; b++) {
                memcpy(s->agent + 0xad0 + b * 0x1a0 + 0x150, &none, 8);
                (s->agent + 0xad0 + b * 0x1a0)[0x159] = 0;
            }
            memcpy(s->controller + 0xc0, &loaded, 8);
            *(uint32_t *)(s->controller + 0xc8) = tpst_bank ^ 1u;
            tpst_at->list[i] = (int)(i % 3);
        }
        tpst_link(tpst_at);
        tpst_at->logged = tpst_at->calls = 0;
        memcpy(tpst_at->tls + 0x300, &before, 8);
        pstamp_before_release();
        pstamp_list(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE));
        assert(pstamp_listed && pstamp_plain(tpst_sync, tpst_at->tls, &tpst_bank, 1) &&
               pstamp_count == TPST_SHIPS);
        double held;
        memcpy(&held, tpst_at->ships[0].controller + 0xc0, 8);
        assert(held == 1.0); /* nothing stored */
        pstamp_drop();
        const uint64_t target = 5;
        if (how == 1) {
            memcpy(tpst_at->entries[4] + tpst_bank * 16u, &target,
                   8); /* an event after the plain stamps' place */
        }
        if (how == 2) {
            tpst_at->list[4] = -1;
            tpst_link(tpst_at);
        } /* a member gone */
        double bad_limit = 0.0;
        if (how == 3) {
            bad_limit = pstamp_limit;
            pstamp_limit = 1e9;
            const double soon = 12.5;
            memcpy(tpst_at->ships[4].agent + 0xad0 + tpst_bank * 0x1a0u + 0x150, &soon, 8);
        } /* a wrong rule */
        const uint64_t list = pstamp_check_list, kind = pstamp_check_kind, store = pstamp_check_store;
        pstamp_check_at = 0;
        assert(path_det_refresh_frame(pstamp_check_refresh, tpst_sync, tpst_at->manager, tpst_at->tls,
                                      X4P(PATH_DET_NAV_VTABLE), &tpst_bank));
        assert((pstamp_check_list != list) == (how == 2) && (pstamp_check_kind != kind) == (how == 1) &&
               (pstamp_check_store != store) == (how == 3));
        if (how == 3) {
            pstamp_limit = bad_limit;
        }
    }
    pstamp_check_list = pstamp_check_kind = pstamp_check_store = pstamp_checks = 0;
    pstamp_recorded = 0;
    /* The wait: off (the semaphore alone), the signal then the semaphore (the list is made), the semaphore alone (the pass
     * laid out nothing), neither (the timeout). */
    HANDLE done = CreateSemaphoreW(NULL, 0, 1, NULL), prior_event = ppar_lists_event;
    assert(done);
    ppar_lists_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    assert(ppar_lists_event);
    stats.active = 1;
    path_det_mask = 3;
    pstamp_mode = 0;
    pstamp_listed = 0;
    const uint64_t lists = pstamp_lists, inlined = pstamp_inline;
    SetEvent(ppar_lists_event);
    ReleaseSemaphore(done, 1, NULL);
    assert(pstamp_wait(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE), done, 1000) == WAIT_OBJECT_0 &&
           !pstamp_listed);
    pstamp_mode = PSTAMP_ON;
    pstamp_before_release(); /* the old signal is gone */
    HANDLE thread = CreateThread(NULL, 0, tpst_signal, done, 0, NULL);
    assert(thread);
    assert(pstamp_wait(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE), done, 5000) == WAIT_OBJECT_0 &&
           pstamp_listed && pstamp_lists == lists + 1);
    assert(WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0);
    CloseHandle(thread);
    pstamp_before_release();
    ReleaseSemaphore(done, 1, NULL);
    assert(pstamp_wait(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE), done, 1000) == WAIT_OBJECT_0 &&
           !pstamp_listed && pstamp_inline == inlined + 1);
    assert(pstamp_wait(tpst_at->manager, X4P(PATH_DET_NAV_VTABLE), done, 10) == WAIT_TIMEOUT &&
           !pstamp_listed);
    char status[1024];
    assert(pstamp_status(status, sizeof(status)) && strstr(status, "mode=on ") &&
           strstr(status, " failures=0"));
    pstamp_restore();
    assert(!pstamp_mode && pstamp_status(status, sizeof(status)) && strstr(status, "mode=off "));
    assert(!pstamp_arm(3) && !pstamp_arm(PSTAMP_ON) && !pstamp_mode); /* no pathing module, no gate */
    CloseHandle(ppar_lists_event);
    ppar_lists_event = prior_event;
    CloseHandle(done);
    stats.active = prior_active;
    path_det_mask = prior_mask;
    ppar_pass_batches = prior_batches;
    memset(&ppar_jobs[0], 0, sizeof(ppar_jobs[0]));
    pstamp_steps = pstamp_lists = pstamp_inline = pstamp_held = pstamp_remade = pstamp_plain_sum =
            pstamp_late_sum = pstamp_unexpected = 0;
    pstamp_late_max = 0;
    path_det_seq_valid = path_det_items_valid = 0;
    path_det_restamp = prior_restamp;
    tpst_zero();
    world_identities = prior;
    world_identity_count = prior_count;
    world_identity_sealed = prior_sealed;
    for (unsigned k = 0; k < 2; k++) {
        free(tpst_w[k]);
        tpst_w[k] = NULL;
    }
    free(identities);
    printf("path stamp: list, plain stamps and the rest equal the walk over 600 steps (%llu plain, %llu late, %llu events); check mode, wait and status PASS\n",
           (unsigned long long)plain, (unsigned long long)late, (unsigned long long)events);
}
/* X4.exe's bytes (a read-only copy): the pins and the refresh's limit on this build. */
static void test_path_stamp_image(const char *path) {
    unsigned char *prior = image;
    image = test_pmath_map(path);
    const double limit = pstamp_limit;
    pstamp_limit = 0.0;
    assert(hash_ok(X4P(PSTAMP_POST), PSTAMP_POST_SIZE, PSTAMP_POST_SHA) && pstamp_read_limit() &&
           pstamp_limit == -0.9999);
    pstamp_limit = limit;
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("path stamp native image tests PASS\n");
}
