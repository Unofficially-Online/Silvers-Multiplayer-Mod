/* Pilot inputs, part: the pass before the pathing release, the Steering substitution, the pins, the
 * request entry's install and the restore. */

#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: state.rs */
static int pilot_install(void);
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* core/gate.c declares it before this module too */
/* session/join/join.h: a joiner's save tick T (it counts session ticks from T+1), else 0. */
static uint64_t join_tick_base(void);
#endif
/* core/gate.c: a joiner before its handover, catching up at its own pace or in a replay that never hands
 * over. Its screen shows the plain steps: no own-ship prediction, no render-only frames. */
#ifndef X4MP_RUST_PILOT_INPUTS /* only this module's C calls it before presentation/ui/speech_local/c_shared.h */
static int join_catching_up(void);
#endif

/* ---- The pass ---- */

/* Main pass boundary, before the pathing pass is released: resolve every slot, choose this tick's records and
 * publish an immutable table for the workers. */
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: release_apply.rs and request_apply.rs */
static int pilot_before_release_using(pilot_find_fn find, void *map, const void *player_object,
                                      void *controller, pilot_refresh_fn refresh,
                                      pilot_authority_fn authority, uint32_t *counter,
                                      const unsigned char *contexts, const unsigned char *flight) {
    if (!pilot_armed) {
        return 1;
    }
    uint64_t tick = stats.issued;
    InterlockedExchange(&pilot_live, 0);
    /* A joiner whose first tick is past take-2 would enter a running window: the records in flight at T, the
     * parked controls, the slots' players and seats are not in the join package. A join saved at take-3 or
     * earlier runs the window's start with everyone. */
    {
        const uint64_t base = join_tick_base();
        if (base && base + 1 + 5 > pilot_start && base + 1 <= pilot_stop + 2 && !pjoin_resume_done) {
            pjoin_note_controls("joiner", tick, counter, contexts, flight, authority, controller);
            /* The resume rebuilds the window's state below, after the slots' resolve; without it, stop 91. */
            if (!pjoin_in_window_diag || tick != base + 1) {
                pilot_stage = "join_inside_window";
                return 0;
            }
            pjoin_resume_pending = 1;
        }
        if (pjoin_park_tick && tick == pjoin_park_tick) {
            pjoin_note_controls("session", tick, counter, contexts, flight, authority, controller);
        }
    }
    if (!pilot_installed && !pilot_install()) {
        pilot_stage = "install";
        return 0;
    }
    InterlockedExchange64(&pilot_frame_applied, 0);
    InterlockedExchange64(&pilot_frame_receipt, 0);
    pdeath_find = find;
    pdeath_map = map;
    pdeath_player = player_object;
    for (unsigned i = 0; i < pilot_slot_count; i++) {
        pilot_resolve(&pilot_slots[i], find, map, player_object);
    }
    if (pjoin_resume_pending) {
        pjoin_resume_pending = 0;
        if (!pjoin_resume(tick, (unsigned char *)controller)) {
            pilot_stage = "join_resume";
            return 0;
        }
        pjoin_resume_done = 1;
    }
    if (pilot_suppress && pnat_armed) {
        if (!pnat_pass(tick, controller, refresh, counter, contexts, flight, authority)) {
            return 0;
        }
    } else if (pilot_suppress) {
        int present = controller != NULL;
        if (tick == pilot_start - PILOT_SUPPRESS_LEAD &&
            !pilot_controls_take(refresh, counter, contexts, present)) {
            pilot_stage = "controls_take";
            return 0;
        }
        if (tick > pilot_start - PILOT_SUPPRESS_LEAD && tick <= pilot_stop &&
            !pilot_controls_check(refresh, counter, contexts, flight, authority, controller, present)) {
            pilot_stage = "authority_lost";
            return 0;
        }
        if (tick == pilot_stop + 1) {
            pilot_controls_release(refresh, counter, present);
        }
    }
    if (!pilot_frame_records(tick)) {
        return 0;
    }
    pilot_locals_pending(tick);
    pilot_frame_tick = tick;
    ++pilot_frames;
    pilot_stage = "live";
    InterlockedExchange(&pilot_live, 1); /* ReleaseSemaphore publishes it to the pass. */
    return 1;
}

/* ---- The Steering substitution ---- */

/* Pathing workers: only XMM1 of an admitted Steering call can differ. */
static uintptr_t pilot_request(request_fn original, void *self, double value, int axis, double epsilon,
                               uintptr_t caller) {
    unsigned group = 0, expected = 0;
    double chosen = value;
    /* Hot path for every other caller: no shared writes. The trampoline stays
     * resident, so a call that passed this test may finish after restoration. */
    unsigned char *native_controller = pnat_request_owner(self);
    if (native_controller) {
        return pnat_request(original, self, value, axis, epsilon, native_controller);
    }
    if (!InterlockedCompareExchange(&pilot_live, 0, 0) || !request_site(caller, &group, &expected)) {
        return original(self, value, axis, epsilon);
    }
    InterlockedIncrement64(&pilot_open);
    InterlockedIncrement64(&pilot_calls);
    if (axis == (int)expected && pilot_frame_tick == stats.issued) {
        unsigned char *solver = (unsigned char *)self - (group ? 0x6a00 : 0x12cd0);
        for (unsigned i = 0; i < pilot_slot_count; i++) {
            pilot_slot *s = &pilot_slots[i];
            unsigned char *actual = NULL;
            float limits[8];
            int forced = 0;
            if (!s->driving || s->solver != solver) {
                continue;
            }
            if (!read_local(s->agent + 0xf80, &actual, 8) || actual != solver) {
                break;
            }
            if (!read_local(s->agent + PILOT_LIMITS, limits, sizeof(limits)) || !pilot_limits_valid(limits)) {
                InterlockedIncrement64(&pilot_bad_limits);
                break;
            }
            chosen = (double)pilot_target(&s->record, limits, group, expected, &forced);
            uint64_t bits;
            memcpy(&bits, &chosen, 8);
            uint64_t mix =
                    lockstep_seed(PILOT_DOMAIN, pilot_frame_tick, s->saved, group * 3 + expected, bits, 0);
            InterlockedIncrement64(&s->applied[group]);
            InterlockedIncrement64(&pilot_frame_applied);
            InterlockedIncrement64(&pilot_applied);
            InterlockedExchangeAdd64(&pilot_frame_receipt, (LONG64)mix);
            InterlockedExchangeAdd64(&pilot_receipt, (LONG64)mix);
            if (forced) {
                InterlockedIncrement64(&pilot_forced);
            }
            break;
        }
    }
    uintptr_t result = original(self, chosen, axis, epsilon); /* Exactly once. */
    InterlockedDecrement64(&pilot_open);
    return result;
}
#endif

/* ---- Pins, install and restore ---- */

#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: entry_install.rs and entry_restore.rs */
static int pilot_pins(void) {
    return hash_ok(X4P(0xced70), 184, "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36");
}
static int pilot_capture_pins(void) {
    if (!pilot_capture_checked) {
        pilot_capture_checked =
                hash_ok(X4P(0x9fc550), 277,
                        "fca3a29a2c0ca40fafa27dac44da67e9b8bd0aa52b3d812c72b72f4ed212ca67") &&
                                hash_ok(X4P(0xd8e5b0), 4712,
                                        "2a2145135a34b685e82fdc774c6e1b255f4e99c3b72ad26eac3a8961bbfaf487") &&
                                hash_ok(X4P(0xb09880), 91,
                                        "46f11b7670b45cff7e4f4e96e0087afa3afb93d491622160803a99bddc7469d3") &&
                                hash_ok(X4P(0xea7600), 77,
                                        "929dedb5c752070cacf8e090a08a8c963e34ed124129184e1951e86d20960fa3") &&
                                hash_ok(X4P(0xea7650), 56,
                                        "d19a760d39407a1e7831ddffddd40702bb2e6ce23ab5d6ba7b6b8173a03f9c3e")
                        ? 1
                        : -1;
    }
    return pilot_capture_checked == 1;
}
static int pilot_suppress_pins(void) {
    if (!pilot_suppress_checked) {
        pilot_suppress_checked =
                hash_ok(X4P(0x179760), 54,
                        "ec618b3d0aa0db0021012ccc43509c3f6c7d0cbaa234f506d7a7b0c08bd474c7") &&
                                hash_ok(X4P(0x175a00), 66,
                                        "712e88aa8e43cf4271c06f866dd64b6a0c2fbf938852efa14138ecc78fc9455e") &&
                                hash_ok(X4P(0xd9cc30), 53,
                                        "71e1d4718f219b147fe6dc46d86dd4e34956b0305aa07babd05f2a6a5c59a91c") &&
                                hash_ok(X4P(0xd9cc30), 137,
                                        "2f09f72542b0e0526df12d2df393b4c5fb2a2a909ac4539162a8125417f6ee27") && /* with its removal tail */
                                hash_ok(X4P(0xd8d9d0), 493,
                                        "01165eddbdd9bfe5cb36d6fc1ce4c84f5f59012df7f92dfd00fe813ff26482f1") &&
                                hash_ok(X4P(0x1252850), 241,
                                        "5fe3f1305271b133209201783f6adffe36e8ab1e64ccdd5eff7ecbbd9302d7f4") && /* context request removal */
                                hash_ok(X4P(0xd8dd50), 81,
                                        "d819afff6cb97c4b41d44bfb9a52a6290cf93cc53659d34ac994e1428cbc0600")
                        ? 1
                        : -1; /* authority predicate */
    }
    return pilot_suppress_checked == 1;
}
static int pilot_install(void) {
    if (pilot_installed) {
        return 1;
    }
    if (!pilot_armed || !stats.active || (boot_options & REQUEST_OPTION) || !thunk ||
        GetCurrentThreadId() != ui_thread || !request_pins() || !pilot_pins() ||
        (pilot_suppress && !pilot_suppress_pins()) || !thunk_slot_ready(REQUEST_TRAMPOLINE)) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + REQUEST_DISPATCH) - (intptr_t)(X4P(REQUEST_RVA) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    memcpy(&pilot_original_word, X4P(REQUEST_RVA), 8);
    pilot_patched_word = pilot_original_word;
    unsigned char *p = (unsigned char *)&pilot_patched_word;
    p[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(p + 1, &rel, 4);
    InterlockedExchange(&pilot_entry_owner, 1); /* Route before the first patched call can arrive. */
    if (!request_swap(pilot_original_word, pilot_patched_word)) {
        InterlockedExchange(&pilot_entry_owner, 0);
        return 0;
    }
    pilot_installed = 1;
    pilot_restored = 0;
    return 1;
}
static int pilot_owned(void) {
    return !pilot_installed || *(volatile uint64_t *)(X4P(REQUEST_RVA)) == pilot_patched_word;
}
static void pilot_restore_using(pilot_refresh_fn refresh, uint32_t *counter, int present) {
    if (!pilot_armed) {
        return;
    }
    pnat_restore(); /* the native pieces first: their routing and dispatch end before the share is released */
    InterlockedExchange(&pilot_live, 0);
    LONG64 open = InterlockedCompareExchange64(&pilot_open, 0, 0);
    if (open > pilot_restore_open) {
        pilot_restore_open = open; /* Never waits for a native call. */
    }
    if (pilot_installed && request_swap(pilot_patched_word, pilot_original_word)) {
        pilot_installed = 0;
        InterlockedExchange(&pilot_entry_owner, 0);
    }
    pilot_controls_release(refresh, counter, present);
    pilot_restored = !pilot_installed && !pilot_controls_owned && (!pnat_armed || pnat_restored);
    if (!pilot_restored) {
        pilot_stage = "restore_refused";
    }
}
static void pilot_restore(void) {
    if (!pilot_armed) {
        return;
    }
    pilot_restore_using((pilot_refresh_fn)(X4P(0xd9cc30)), (uint32_t *)(X4P(0x2f4b7e4)),
                        pilot_controls_present);
}

#endif

/* ---- X4's PlayerController, and the pass on the image ---- */

#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: release_apply.rs and request_apply.rs */
static unsigned char *pilot_player_controller(void) {
    unsigned char *controller;
    uintptr_t vtable = 0;
    if (!pilot_capture_pins()) {
        return NULL;
    }
    controller = ((pilot_controller_fn)(X4P(0x9fc550)))(X4P(0x3d196f0));
    return controller && read_local(controller, &vtable, 8) && vtable == (uintptr_t)(X4P(0x2c39488))
                   ? controller
                   : NULL;
}
static int pilot_before_release(void) {
    unsigned char *controller = pilot_player_controller(), *object = NULL;
    if (controller && !read_local(controller + 0x28, &object, 8)) {
        object = NULL;
    }
    return pilot_before_release_using((pilot_find_fn)(X4P(0xced70)), *(void **)(X4P(0x6cf1500)), object,
                                      controller, (pilot_refresh_fn)(X4P(0xd9cc30)),
                                      (pilot_authority_fn)(X4P(0xd8dd50)), (uint32_t *)(X4P(0x2f4b7e4)),
                                      X4P(0x2f4b829), X4P(0x2f4b828));
}
#endif
