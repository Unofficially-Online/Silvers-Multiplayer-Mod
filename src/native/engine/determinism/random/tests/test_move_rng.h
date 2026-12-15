/* native_gate_move_rng: a Move of the station people or a signal leak runs on a word keyed by tick, object and class,
 * the caller's word untouched; inactive, off the simulation thread or without a word it passes through. */
static uint64_t *test_mrng_word, test_mrng_seen;
static unsigned test_mrng_draws;
static void test_mrng_original(void *self) {
    (void)self;
    test_mrng_seen = *test_mrng_word;
    for (unsigned i = 0; i < test_mrng_draws; i++) {
        uint64_t s = *test_mrng_word * 0x5851f42d4c957f2dULL + 0x14057b7ef767814fULL;
        *test_mrng_word = (s >> 30) | (s << 34);
    }
}
static uint64_t test_mrng_body_npc, test_mrng_body_alt;
static void test_mrng_original_body(void *self) {
    (void)self;
    test_mrng_body_npc = bclk_npc;
    test_mrng_body_alt = bclk_alt;
}
static double test_bclk_time, test_bclk_x4_elapsed, test_bclk_x4_remaining;
static double test_bclk_now(void) {
    return test_bclk_time;
}
static double test_bclk_x4(unsigned which, void *self, uint64_t character, uint64_t motion) {
    (void)self;
    (void)character;
    (void)motion;
    return which == 1 ? test_bclk_x4_remaining : test_bclk_x4_elapsed;
}
static void test_move_rng(void) {
    const uint64_t saved_issued = stats.issued;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    const int saved_phase = boot_phase;
    unsigned char object[16];
    memset(object, 0, sizeof(object));
    uint64_t word = 0x99;
    test_mrng_word = &word;
    test_mrng_draws = 2;
    memset((void *)mrng_calls, 0, sizeof(mrng_calls));
    memset((void *)mrng_drew, 0, sizeof(mrng_drew));
    memset((void *)mrng_draws, 0, sizeof(mrng_draws));
    mrng_unkeyed = mrng_foreign = mrng_unknown = mrng_failures = 0;
    mrng_tick = UINT64_MAX;
    /* Inactive: the caller's word. */
    mrng_active = 0;
    mrng_run(0, test_mrng_original, &word, object);
    assert(test_mrng_seen == 0x99 && word != 0x99 && mrng_calls[0] == 1 && !mrng_drew[0]);
    /* Active, an object without a portable ID: keyed by its ordinal in the tick; the caller's word stays. */
    stats.active = 1;
    boot_phase = 3;
    stats.issued = 500;
    ui_thread = GetCurrentThreadId();
    mrng_active = 1;
    word = 0x99;
    mrng_run(0, test_mrng_original, &word, object);
    assert(word == 0x99 && test_mrng_seen == lockstep_seed(MRNG_DOMAIN, 500, 0, 0, 1, 0) &&
           mrng_drew[0] == 1 && mrng_draws[0] == 2 && mrng_unkeyed == 1);
    mrng_run(0, test_mrng_original, &word, object);
    assert(word == 0x99 && test_mrng_seen == lockstep_seed(MRNG_DOMAIN, 500, 0, 0, 2, 0));
    mrng_run(1, test_mrng_original, &word, object);
    assert(word == 0x99 && test_mrng_seen == lockstep_seed(MRNG_DOMAIN, 500, 0, 1, 1, 0) &&
           mrng_draws[1] == 2);
    stats.issued = 501;
    mrng_run(0, test_mrng_original, &word, object);
    assert(test_mrng_seen == lockstep_seed(MRNG_DOMAIN, 501, 0, 0, 1, 0)); /* a new tick: ordinals from 1 */
    /* The same tick, object and class give the same word whatever the caller's word is. */
    {
        const uint64_t first = test_mrng_seen;
        mrng_tick = UINT64_MAX;
        word = 0x1234567;
        mrng_run(0, test_mrng_original, &word, object);
        assert(test_mrng_seen == first && word == 0x1234567);
    }
    /* No draws: counted as a call only. */
    {
        const LONG64 drew = mrng_drew[0];
        test_mrng_draws = 0;
        mrng_run(0, test_mrng_original, &word, object);
        assert(mrng_drew[0] == drew);
        test_mrng_draws = 2;
    }
    /* Off the simulation thread, before the first tick, without a word: straight through. */
    ui_thread = GetCurrentThreadId() + 1;
    word = 0x99;
    mrng_run(0, test_mrng_original, &word, object);
    assert(test_mrng_seen == 0x99 && word != 0x99 && mrng_foreign == 1);
    ui_thread = GetCurrentThreadId();
    stats.issued = 0;
    word = 0x99;
    mrng_run(0, test_mrng_original, &word, object);
    assert(test_mrng_seen == 0x99 && word != 0x99);
    stats.issued = 501;
    {
        const LONG64 calls = mrng_calls[1];
        test_mrng_word = &word;
        mrng_run(1, test_mrng_original, NULL, object);
        assert(mrng_calls[1] == calls + 1);
    }
    {
        char status[512];
        assert(mrng_status(status, sizeof(status)) > 0 && strstr(status, "installed=0 npc=") &&
               strstr(status, " foreign=1 ") && strstr(status, " failures=0"));
    }
    /* The animation clock: for the NPC whose Move runs, a noted play answers by the simulation's time; the motion's
     * key is its low 24 bits and its type byte (the other bits of a handle are this process's). */
    {
        double elapsed = 0, whole = 0;
        bclk_now_override = test_bclk_now;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        bclk_answers = 0;
        bclk_clock_on = 1;
        bclk_inside = 1;
        bclk_npc = 0x77;
        ui_thread = GetCurrentThreadId();
        bclk_entry_t *e = bclk_entry(0x77, bclk_motion_key(0x0000000700000021ULL), 1);
        e->start = 10.0;
        e->whole = 0.8333;
        test_bclk_time = 10.5;
        assert(bclk_clock(0xbe877707cf000021ULL, &elapsed, &whole) && fabs(elapsed - 0.5) < 1e-9 &&
               whole == 0.8333 && bclk_answers == 1);
        test_bclk_time = 9.0;
        assert(bclk_clock(0x0000000700000021ULL, &elapsed, &whole) && elapsed == 0.0); /* never negative */
        /* Over by this clock: answered so for the rest of that tick, spent from the next (X4 answers again). */
        stats.issued = 700;
        test_bclk_time = 11.0;
        assert(bclk_clock(0x0000000700000021ULL, &elapsed, &whole) && elapsed >= whole &&
               e->over_tick == 700);
        assert(bclk_clock(0x0000000700000021ULL, &elapsed, &whole));
        stats.issued = 701;
        assert(!bclk_clock(0x0000000700000021ULL, &elapsed, &whole));
        e->over_tick = 0;
        test_bclk_time = 10.5;
        stats.issued = 501;
        assert(!bclk_clock(0x0000000700000022ULL, &elapsed, &whole) &&
               !bclk_clock(0x0000000800000021ULL, &elapsed, &whole)); /* another motion, another type */
        bclk_npc = 0x78;
        assert(!bclk_clock(0x0000000700000021ULL, &elapsed, &whole)); /* another person */
        bclk_npc = 0x77;
        e->whole = -1;
        assert(!bclk_clock(0x0000000700000021ULL, &elapsed,
                           &whole)); /* a play without a control: X4's answers */
        e->whole = 0.8333;
        bclk_inside = 0;
        assert(!bclk_clock(0x0000000700000021ULL, &elapsed, &whole)); /* outside a Move */
        bclk_inside = 1;
        bclk_clock_on = 0;
        assert(!bclk_clock(0x0000000700000021ULL, &elapsed, &whole)); /* off */
        bclk_inside = 0;
        bclk_npc = 0;
        bclk_now_override = NULL;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        bclk_answers = 0;
    }
    /* An animation without a noted play (native_gate_body_clock_observe): its first ask in the body's Move takes a note
     * from X4's answers, a forward step of X4's elapsed corrects the start (a stale first sight on a client that steps it
     * rarely), and once over by this clock it stays over until X4 starts it again; a noted play's note is left alone. */
    {
        double elapsed = 0, whole = 0;
        const uint64_t m = 0x0000000700000010ULL, character = 0x0000000400001234ULL;
        bclk_now_override = test_bclk_now;
        bclk_x4_override = test_bclk_x4;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        bclk_answers = bclk_observed = bclk_refined = 0;
        bclk_clock_on = 1;
        bclk_observe_on = 1;
        bclk_inside = 1;
        bclk_npc = 0x91;
        ui_thread = GetCurrentThreadId();
        stats.issued = 800;
        test_bclk_time = 20.0333;
        test_bclk_x4_elapsed = 0.0;
        test_bclk_x4_remaining = 3.4812; /* stale: started at 20.0 */
        bclk_observe(NULL, character, m);
        assert(bclk_observed == 1);
        assert(bclk_clock(m, &elapsed, &whole) && fabs(elapsed) < 1e-9 && fabs(whole - 3.4812) < 1e-9);
        stats.issued = 801;
        test_bclk_time = 20.0667;
        bclk_observe(NULL, character, m);
        assert(!bclk_refined); /* X4 has not stepped: runs on */
        assert(bclk_clock(m, &elapsed, &whole) && fabs(elapsed - (20.0667 - 20.0333)) < 1e-9);
        stats.issued = 802;
        test_bclk_time = 20.1;
        test_bclk_x4_elapsed = 0.1;
        bclk_observe(NULL, character, m);
        assert(bclk_refined == 1); /* exact step */
        assert(bclk_clock(m, &elapsed, &whole) && fabs(elapsed - 0.1) < 1e-9);
        stats.issued = 900;
        test_bclk_time = 23.5;
        test_bclk_x4_elapsed = 3.5;
        bclk_observe(NULL, character, m);
        assert(bclk_clock(m, &elapsed, &whole) && elapsed >= whole);
        stats.issued = 901;
        test_bclk_time = 23.5333;
        bclk_observe(NULL, character, m);
        assert(bclk_clock(m, &elapsed, &whole) && elapsed == whole && bclk_observed == 1);
        stats.issued = 902;
        test_bclk_time = 23.5667;
        test_bclk_x4_elapsed = 0.0333;
        bclk_observe(NULL, character, m); /* X4 restarts it: still over */
        assert(bclk_observed == 1 && bclk_clock(m, &elapsed, &whole) && elapsed == whole);
        bclk_played(NULL, character, m, 0, 1);
        assert(!bclk_entry(0x91, bclk_motion_key(m), 0)->observed); /* a play notes it (declined: X4) */
        assert(!bclk_clock(m, &elapsed, &whole));
        bclk_entry_t *noted = bclk_entry(0x91, bclk_motion_key(0x0000000700000011ULL), 1);
        noted->start = 23.0;
        noted->whole = 1.0;
        bclk_observe(NULL, character, 0x0000000700000011ULL);
        assert(!noted->observed && noted->start == 23.0 && bclk_observed == 1); /* a noted play */
        bclk_observe_on = 0;
        bclk_observe(NULL, character, 0x0000000700000012ULL);
        assert(!bclk_clock(0x0000000700000012ULL, &elapsed, &whole) &&
               bclk_observed == 1); /* off: X4 answers */
        bclk_inside = 0;
        bclk_observe_on = 1;
        bclk_observe(NULL, character, 0x0000000700000013ULL);
        assert(bclk_observed == 1); /* outside a Move */
        {
            char status[512];
            assert(mrng_status(status, sizeof(status)) > 0 && strstr(status, " observed=1/1/2"));
        }
        bclk_observe_on = 0;
        bclk_clock_on = 0;
        bclk_inside = 0;
        bclk_npc = 0;
        bclk_x4_override = NULL;
        bclk_now_override = NULL;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        bclk_answers = bclk_observed = bclk_refined = 0;
        stats.issued = 501;
    }
    /* Two clients see different elapsed samples on load. Check the end tick and both digests. */
    {
        const uint64_t m = 0x0000000700000015ULL, later = 0x0000000700000016ULL,
                       character = 0x0000000400004321ULL;
        uint64_t over[2] = {0, 0}, digest[2] = {0, 0}, x4[2] = {0, 0};
        double start[2] = {0, 0};
        bclk_now_override = test_bclk_now;
        bclk_x4_override = test_bclk_x4;
        ui_thread = GetCurrentThreadId();
        for (int mode = 2; mode >= 1; mode--) {
            for (int client = 0; client < 2; client++) {
                double elapsed = 0, whole = 0;
                memset(bclk_entries, 0, sizeof(bclk_entries));
                bclk_answers = bclk_observed = bclk_refined = 0;
                bclk_load_mode = 0;
                bclk_installed = 1;
                bclk_clock_on = 1;
                bclk_observe_on = 1;
                stats.issued = 0;
                assert(!bclk_load_arm(3) && bclk_load_arm(mode) && bclk_load_mode == mode &&
                       bclk_load_arm(mode));
                bclk_inside = 1;
                bclk_npc = 0x534a8;
                test_bclk_time = 100.0;
                test_bclk_x4_elapsed = client ? 0.0 : 0.1333;
                test_bclk_x4_remaining = client ? 2.9667 : 2.8334;
                bclk_observe(NULL, character, m); /* a boot-frame ask */
                assert(mode == 2 ? (bclk_load_boot == 1 && !bclk_observed)
                                 : (bclk_observed == 1 && !bclk_load_boot));
                memset(bclk_entries, 0, sizeof(bclk_entries));
                bclk_observed = 0;
                stats.issued = 1;
                test_bclk_time = 100.0333;
                test_bclk_x4_elapsed = client ? 0.0333 : 0.1667;
                bclk_observe(NULL, character, m);
                assert(bclk_observed == 1 && bclk_load_notes == 1 && bclk_load_t0 == 100.0333);
                bclk_entry_t *e = bclk_entry(0x534a8, bclk_motion_key(m), 0);
                assert(e && e->observed &&
                       (mode == 2 ? (e->start == 100.0333 && isinf(e->seen) && bclk_load_applied == 1)
                                  : (fabs(e->start - (client ? 100.0 : 99.8666)) < 1e-9 &&
                                     !bclk_load_applied)));
                stats.issued = 2;
                test_bclk_time = 100.0667;
                test_bclk_x4_elapsed += client ? 0.0333 : 0.1;
                bclk_observe(NULL, character, m);
                assert(mode == 2 ? !bclk_refined : bclk_refined == 1); /* the rule's note is never refined */
                for (uint64_t t = 3; t < 200 && !over[client]; t++) {
                    stats.issued = t;
                    test_bclk_time = 100.0 + t / 30.0;
                    if (bclk_clock(m, &elapsed, &whole) && elapsed >= whole) {
                        over[client] = t;
                    }
                }
                /* Started after t0 + the slack: X4's note, refinable. */
                stats.issued = 300;
                test_bclk_time = 110.0;
                test_bclk_x4_elapsed = 0.5;
                test_bclk_x4_remaining = 1.0;
                bclk_observe(NULL, character, later);
                e = bclk_entry(0x534a8, bclk_motion_key(later), 0);
                assert(e && fabs(e->start - 109.5) < 1e-9 && !isinf(e->seen) && bclk_load_notes == 1);
                digest[client] = bclk_load_digest;
                x4[client] = bclk_load_x4_digest;
                start[client] = bclk_entry(0x534a8, bclk_motion_key(m), 0)->start;
                {
                    char status[600];
                    assert(mrng_status(status, sizeof(status)) > 0 &&
                           strstr(status, mode == 2 ? " load=2/1/1/1/" : " load=1/1/0/0/"));
                }
                if (client) {
                    assert(digest[0] == digest[1] && x4[0] != x4[1]);
                    if (mode == 2) {
                        assert(over[0] == over[1] && over[0] == 91 &&
                               start[0] == start[1]); /* 100.0333 + 3.0 at 100 + 91/30 */
                    } else {
                        assert(over[0] == 85 &&
                               over[1] == 91); /* X4's copies: 99.8 + 3.0001 and 100.0001 + 3.0 */
                    }
                    over[0] = over[1] = 0;
                }
                stats.issued = 5;
                assert(!bclk_load_arm(mode == 2 ? 1 : 2) &&
                       bclk_load_mode == mode); /* no change after the first step */
            }
        }
        bclk_inside = 0;
        bclk_npc = 0;
        bclk_clock_on = 0;
        bclk_observe_on = 0;
        bclk_installed = 0;
        bclk_load_mode = 0;
        bclk_load_reset();
        bclk_x4_override = NULL;
        bclk_now_override = NULL;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        bclk_answers = bclk_observed = bclk_refined = 0;
        stats.issued = 501;
    }
    /* A play outside its body's Move: the asks inside a Move name the character's body (key: its 24-bit index and type byte);
     * a play in the simulation's own scope elsewhere is that body's, one in a client's own scope (sim 0) is nobody's; a
     * character two bodies asked about is nobody's either. */
    {
        int outside = 0;
        memset(bclk_chars, 0, sizeof(bclk_chars));
        bclk_ambiguous = 0;
        bclk_clock_on = 1;
        ui_thread = GetCurrentThreadId();
        bclk_inside = 1;
        bclk_npc = 0x77;
        bclk_asked(0x000000043e007b59ULL);
        assert(bclk_play_npc(0x000000043e007b59ULL, 1, &outside) == 0x77 &&
               !outside); /* inside: the Move's own */
        bclk_inside = 0;
        bclk_npc = 0;
        assert(bclk_play_npc(0x00000004be007b59ULL, 1, &outside) == 0x77 &&
               outside); /* outside: the asker's (other junk bits) */
        assert(bclk_play_npc(0x000000043e007b59ULL, 0, &outside) == 0 && !outside); /* a client's own scope */
        assert(bclk_play_npc(0x000000043e007b5aULL, 1, &outside) == 0 &&
               !outside); /* a character no Move asked about */
        assert(bclk_play_npc(0x000000053e007b59ULL, 1, &outside) == 0); /* another type */
        bclk_inside = 1;
        bclk_npc = 0x78;
        bclk_asked(0x000000043e007b59ULL);
        bclk_inside = 0;
        bclk_npc = 0;
        assert(bclk_ambiguous == 1 &&
               bclk_play_npc(0x000000043e007b59ULL, 1, &outside) == 0); /* two bodies: nobody's */
        bclk_inside = 1;
        bclk_npc = 0x79;
        bclk_clock_on = 0;
        bclk_asked(0x0000000400001234ULL);
        bclk_inside = 0;
        bclk_npc = 0;
        bclk_clock_on = 1;
        assert(bclk_play_npc(0x0000000400001234ULL, 1, &outside) == 0); /* the clock off: nothing recorded */
        {
            char status[512];
            assert(mrng_status(status, sizeof(status)) > 0 && strstr(status, " outside=0/1"));
        }
        bclk_clock_on = 0;
        memset(bclk_chars, 0, sizeof(bclk_chars));
        bclk_ambiguous = 0;
    }
    /* A play outside every Move waits for its body (7 Dec, game 134224 at 4,842): the first ask about that character and
     * motion inside a body's Move takes it, with the play's time and X4's length at the play, also over an earlier play's
     * spent note of the same motion (which had left X4's camera-dependent control answering on one client). A play in a
     * client's own scope waits for nobody; a waiting play nobody asks about is dropped after BCLK_PENDING_TICKS. */
    {
        double elapsed = 0, whole = 0;
        const uint64_t m = 0x0000000700000030ULL, character = 0x0000000400006fbfULL;
        bclk_now_override = test_bclk_now;
        bclk_x4_override = test_bclk_x4;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        memset(bclk_pending, 0, sizeof(bclk_pending));
        bclk_pending_taken = bclk_pending_expired = bclk_plays = bclk_outside = bclk_noted = 0;
        bclk_clock_on = 1;
        bclk_observe_on = 1;
        ui_thread = GetCurrentThreadId();
        bclk_entry_t *old = bclk_entry(0x8010, bclk_motion_key(m), 1);
        old->start = 190.0;
        old->whole = 2.3333;
        old->over_tick = 4700; /* spent */
        stats.issued = 4785;
        test_bclk_time = 199.375;
        test_bclk_x4_remaining = 2.3333332538604736;
        test_bclk_x4_elapsed = 0.0;
        bclk_inside = 0;
        bclk_npc = 0;
        bclk_played(NULL, character, m, 1, 1);
        assert(bclk_outside == 1 && bclk_pending[0].used &&
               !bclk_entry(0x8010, bclk_motion_key(m), 0)->observed);
        bclk_played(NULL, character, m, 1, 0);
        assert(!bclk_pending[1].used && bclk_outside == 1); /* a client's own scope */
        stats.issued = 4786;
        test_bclk_time = 199.375 + 1.0 / 24;
        test_bclk_x4_elapsed = 0.0416666716;
        test_bclk_x4_remaining = 2.2916665;
        bclk_inside = 1;
        bclk_npc = 0x8011;
        bclk_adopt(0x0000000400006fc0ULL, m);
        assert(bclk_pending_taken == 0); /* another character */
        bclk_npc = 0x8010;
        bclk_adopt(character, 0x0000000700000031ULL);
        assert(bclk_pending_taken == 0); /* another motion */
        bclk_adopt(0x00000204aa006fbfULL, m);
        assert(bclk_pending_taken == 1 && !bclk_pending[0].used); /* its body (junk bits) */
        assert(old->start == 199.375 && old->whole == 2.3333332538604736 && !old->over_tick &&
               !old->observed);
        assert(bclk_clock(m, &elapsed, &whole) && fabs(elapsed - 1.0 / 24) < 1e-9);
        stats.issued = 4840;
        test_bclk_time = 199.375 + 55.0 / 24;
        assert(bclk_clock(m, &elapsed, &whole) && elapsed < whole);
        stats.issued = 4841;
        test_bclk_time = 199.375 + 56.0 / 24;
        assert(bclk_clock(m, &elapsed, &whole) && elapsed >= whole); /* over at 4,841 */
        bclk_inside = 0;
        stats.issued = 5000;
        bclk_played(NULL, character, m, 1, 1);
        stats.issued = 5031;
        bclk_inside = 1;
        bclk_adopt(character, m);
        assert(bclk_pending_taken == 1 && bclk_pending_expired == 1); /* too late */
        {
            char status[600];
            assert(mrng_status(status, sizeof(status)) > 0 && strstr(status, " pending=1/1"));
        }
        bclk_inside = 0;
        bclk_npc = 0;
        bclk_clock_on = 0;
        bclk_observe_on = 0;
        bclk_x4_override = NULL;
        bclk_now_override = NULL;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        memset(bclk_pending, 0, sizeof(bclk_pending));
        bclk_pending_taken = bclk_pending_expired = bclk_plays = bclk_outside = bclk_noted = bclk_answers = 0;
        stats.issued = 501;
    }
    /* A body without a portable ID (3 Dec): its Move keys the clock by its runtime ID, so its first play is noted;
     * in a later Move, with a portable ID, the note is found under the runtime key and moved to the portable ID. */
    {
        unsigned char body[16];
        const uint64_t runtime = 0x4242, alt = BCLK_RUNTIME_TAG | 0x4242, motion = 0x0000000700000010ULL,
                       character = 0x000000043f007efaULL;
        double elapsed = 0, whole = 0;
        memset(body, 0, sizeof(body));
        memcpy(body + 8, &runtime, 8);
        stats.active = 1;
        boot_phase = 3;
        stats.issued = 600;
        ui_thread = GetCurrentThreadId();
        mrng_active = 1;
        mrng_tick = UINT64_MAX;
        word = 0x99;
        mrng_run(0, test_mrng_original_body, &word, body);
        assert(test_mrng_body_npc == alt && test_mrng_body_alt == alt && !bclk_alt && !bclk_inside &&
               word == 0x99);
        mrng_run(1, test_mrng_original_body, &word, body);
        assert(test_mrng_body_alt == 0); /* a signal leak has no body */
        bclk_now_override = test_bclk_now;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        memset(bclk_chars, 0, sizeof(bclk_chars));
        bclk_answers = bclk_runtime_plays = bclk_rekeyed = bclk_ambiguous = 0;
        bclk_clock_on = 1;
        bclk_inside = 1;
        bclk_npc = alt;
        bclk_alt = alt;
        bclk_played(NULL, character, motion, 0, 1);
        assert(bclk_runtime_plays == 1 && bclk_entry(alt, bclk_motion_key(motion), 0)); /* counted */
        bclk_entry_t *noted = bclk_entry(alt, bclk_motion_key(motion), 0);
        noted->start = 20.0;
        noted->whole = 3.6; /* as a started play notes it */
        bclk_asked(character);
        stats.issued = 601;
        bclk_npc = 0x800258e538def452ULL;
        test_bclk_time = 20.0333; /* its next Move, with its portable ID */
        bclk_asked(character);
        assert(!bclk_ambiguous && bclk_char_npc(character) == 0x800258e538def452ULL);
        assert(bclk_clock(motion, &elapsed, &whole) && fabs(elapsed - 0.0333) < 1e-9 && whole == 3.6 &&
               bclk_rekeyed == 1);
        assert(!bclk_entry(alt, bclk_motion_key(motion), 0) &&
               bclk_entry(0x800258e538def452ULL, bclk_motion_key(motion), 0));
        assert(bclk_clock(motion, &elapsed, &whole) && bclk_rekeyed == 1); /* moved once */
        bclk_npc = 0x800258e538def453ULL;
        bclk_alt = BCLK_RUNTIME_TAG | 0x4243;
        assert(!bclk_clock(motion, &elapsed, &whole)); /* another body: none */
        {
            char status[512];
            assert(mrng_status(status, sizeof(status)) > 0 && strstr(status, " runtime=1/1"));
        }
        bclk_inside = 0;
        bclk_npc = 0;
        bclk_alt = 0;
        bclk_clock_on = 0;
        bclk_now_override = NULL;
        memset(bclk_entries, 0, sizeof(bclk_entries));
        memset(bclk_chars, 0, sizeof(bclk_chars));
        bclk_answers = bclk_runtime_plays = bclk_rekeyed = bclk_ambiguous = bclk_plays = 0;
    }
    /* Arming: a zero image (no pins) refuses and installs nothing. */
    stats.issued = 0;
    boot_phase = 0;
    assert(!mrng_arm() && !mrng_installed);
    mrng_active = 0;
    memset((void *)mrng_calls, 0, sizeof(mrng_calls));
    memset((void *)mrng_drew, 0, sizeof(mrng_drew));
    memset((void *)mrng_draws, 0, sizeof(mrng_draws));
    mrng_unkeyed = mrng_foreign = mrng_unknown = mrng_failures = 0;
    mrng_tick = UINT64_MAX;
    mrng_stage = "idle";
    stats.issued = saved_issued;
    ui_thread = saved_ui;
    stats.active = saved_active;
    boot_phase = saved_phase;
    puts("move RNG: a keyed word per tick, object and class, the caller's word untouched, pass-through cases, a body's clock under its runtime key until it has a portable ID, arming refusal PASS");
}
