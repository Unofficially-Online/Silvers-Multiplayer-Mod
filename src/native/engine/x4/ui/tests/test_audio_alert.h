
#define TEST_LAUD_PLAYER_SIZE 0x6a00u
static unsigned char test_laud_players[PILOT_SLOTS + 1]
                                      [TEST_LAUD_PLAYER_SIZE];   /* [1]: player 1's object, [k]: P_k */
static unsigned char test_laud_ships[PILOT_SLOTS + 1][16], test_laud_enemy[16], test_laud_npc[16];
static void *test_laud_pilot_of[PILOT_SLOTS + 1];   /* GetPilot's answer for test_laud_ships[k] */
static double test_laud_now_value;
static int test_laud_now_ok = 1;
static int test_laud_now(double *now) {
    *now = test_laud_now_value;
    return test_laud_now_ok;
}
static void **test_laud_pilot(const void *object, void **out) {
    *out = NULL;
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        if (object == test_laud_ships[k]) {
            *out = test_laud_pilot_of[k];
        }
    }
    if (object == test_laud_enemy) {
        *out = test_laud_npc;
    }
    return out;
}
static unsigned test_laud_events, test_laud_alerts;
static void *test_laud_event_args[3];
static void *test_laud_event(void *event, void *attacker, void *target) {
    ++test_laud_events;
    test_laud_event_args[0] = event;
    test_laud_event_args[1] = attacker;
    test_laud_event_args[2] = target;
    return event;
}
static int test_laud_alert_fault;
static void test_laud_alert(void *player, void *source, double now) {
    ++test_laud_alerts;
    if (source != player) {
        return;
    }
    double cooldown;
    memcpy(&cooldown, (unsigned char *)player + LAUD_ALERT_COOLDOWN, 8);
    if (!(now > cooldown)) {
        return;
    }
    uint64_t id = 0x25, minus_one;
    const double m = -1.0;
    memcpy(&minus_one, &m, 8);
    laud_alert_sound((void *)test_laud_enemy, &id, (void *)test_laud_npc, player, 0, 0, 0, 0, 0, 0, 0,
                     minus_one, 0x51, 0, 0);
    if (test_laud_alert_fault) {
        *(volatile unsigned char *)(uintptr_t)8 = 1;   /* an access violation inside X4's listener */
    }
    cooldown = now + 5.0;
    memcpy((unsigned char *)player + LAUD_ALERT_COOLDOWN, &cooldown, 8);
}
static double test_laud_cooldown(unsigned k) {
    double v;
    memcpy(&v, test_laud_players[k] + LAUD_ALERT_COOLDOWN, 8);
    return v;
}
static void test_laud_set_cooldown(unsigned k, double v) {
    memcpy(test_laud_players[k] + LAUD_ALERT_COOLDOWN, &v, 8);
}

static void test_laud_sound_routing(void) {
    uint64_t id = 0x25, minus_one;
    const double m = -1.0;
    memcpy(&minus_one, &m, 8);

    for (unsigned n = 1; n <= PILOT_SLOTS;
         n += (n == 1 ? 2u : PILOT_SLOTS - 3u)) {   /* clients of slots 1, 3 and 8 */
        stats.slot = n;
        for (unsigned k = 1; k <= PILOT_SLOTS; k += (k == 1 ? 2u : PILOT_SLOTS - 3u)) {
            test_laud_sounds = 0;
            memset(test_laud_sound_args, 0xff, sizeof(test_laud_sound_args));
            const uint64_t got =
                    laud_alert_sound((void *)test_laud_enemy, &id, (void *)test_laud_npc,
                                     test_laud_players[k], 0, 0, 0, 0, 0, 0, 0, minus_one, 0x51, 0, 0);
            if (k == n) {
                assert(got == 7 && test_laud_sounds == 1 &&
                       test_laud_sound_args[0] == (uint64_t)(uintptr_t)test_laud_enemy &&
                       test_laud_sound_args[1] == 0x25 &&
                       test_laud_sound_args[2] == (uint64_t)(uintptr_t)test_laud_npc &&
                       test_laud_sound_args[3] == 0 &&   /* X4's emitter: none */
                       test_laud_sound_args[11] == minus_one && test_laud_sound_args[12] == 0x51 &&
                       !test_laud_sound_args[14]);
            } else {
                assert(!got && !test_laud_sounds);
            }
        }
    }
    assert(laud_alert_own == 3 && laud_alert_dropped == 6 && !laud_alert_other);
    /* an object of nobody's: as it came; switched off or no session: as it came */
    stats.slot = 3;
    test_laud_sounds = 0;
    laud_alert_sound(NULL, &id, NULL, test_laud_npc, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    assert(test_laud_sounds == 1 && laud_alert_other == 1);
    laud_on = 0;
    laud_alert_sound(NULL, &id, NULL, test_laud_players[1], 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    laud_on = 1;
    stats.active = 0;
    laud_alert_sound(NULL, &id, NULL, test_laud_players[1], 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    stats.active = 1;
    assert(test_laud_sounds == 3 && laud_alert_dropped == 6);
    laud_reset();
}

static void test_laud_listener_guards(unsigned k, unsigned other, unsigned char *event) {
    /* inside slot k's scope X4 has P_k in the pilot post and tells it itself: no second listener
     * call */
    test_laud_pilot_of[k] = test_laud_players[k];
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    assert(test_laud_alerts == 5 && laud_alert_x4 == 1);
    test_laud_pilot_of[k] = test_laud_npc;
    /* not seated, switched off, no session, no time: nothing (X4's constructor always) */
    pslots[k].seated = 0;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    pslots[k].seated = 1;
    laud_alert_on = 0;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    laud_alert_on = 1;
    laud_on = 0;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    laud_on = 1;
    stats.active = 0;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    stats.active = 1;
    test_laud_now_ok = 0;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    test_laud_now_ok = 1;
    assert(test_laud_alerts == 5 && test_laud_events == 14 && laud_alert_runs == 5);
    /* client 1 and the other slot's client: slot k's ship attacked there tells nobody (and plays
     * nothing) */
    stats.slot = 1;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    stats.slot = other;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    assert(test_laud_alerts == 5 && test_laud_sounds == 4);
    /* X4's listener raises: P_k's field is X4's again, the cooldown not taken */
    stats.slot = k;
    test_laud_now_value = 500.0;
    test_laud_alert_fault = 1;
    int raised = 0;
    __try {
        laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        raised = 1;
    }
    test_laud_alert_fault = 0;
    assert(raised && test_laud_cooldown(k) == 1234.0 && laud_alert_next[k] == 300.0 + 5.0);
    for (unsigned j = 1; j <= PILOT_SLOTS; j++) {
        assert(test_laud_cooldown(j) == 1234.0);   /* every player object as X4 left it */
    }
}

static void test_laud_listener(unsigned k) {
    const unsigned other = k == 3 ? PILOT_SLOTS : 3u;
    laud_reset();
    test_laud_events = test_laud_alerts = test_laud_sounds = 0;
    for (unsigned j = 1; j <= PILOT_SLOTS; j++) {
        test_laud_set_cooldown(j, 1234.0);   /* X4's own value in every player object */
    }
    unsigned char event[0x28];
    /* client k: the enemy attacks slot k's ship */
    stats.slot = k;
    test_laud_now_value = 100.0;
    assert(laud_attack_event(event, test_laud_enemy, test_laud_ships[k]) == event && test_laud_events == 1 &&
           test_laud_event_args[0] == event && test_laud_event_args[1] == test_laud_enemy &&
           test_laud_event_args[2] == test_laud_ships[k]);
    assert(test_laud_alerts == 1 && test_laud_sounds == 1 && laud_alert_own == 1 && laud_alert_runs == 1);
    assert(test_laud_cooldown(k) == 1234.0 &&
           laud_alert_next[k] == 105.0);           /* P_k as before; this client's 105 */
    /* within the cooldown: X4's listener runs, no alert; past it: the alert again */
    test_laud_now_value = 103.0;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    assert(test_laud_alerts == 2 && test_laud_sounds == 1 && laud_alert_next[k] == 105.0 &&
           test_laud_cooldown(k) == 1234.0);
    test_laud_now_value = 105.5;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[k]);
    assert(test_laud_alerts == 3 && test_laud_sounds == 2 && laud_alert_next[k] == 110.5 &&
           laud_alert_runs == 3);
    /* slot k's ship attacks (the attacker's post): its player's too, once when it is both */
    test_laud_now_value = 200.0;
    laud_attack_event(event, test_laud_ships[k], test_laud_enemy);
    assert(test_laud_alerts == 4 && test_laud_sounds == 3);
    test_laud_now_value = 300.0;
    laud_attack_event(event, test_laud_ships[k], test_laud_ships[k]);
    assert(test_laud_alerts == 5 && test_laud_sounds == 4);
    /* another slot's ship, player 1's ship, two enemies: nothing on client k */
    test_laud_now_value = 400.0;
    laud_attack_event(event, test_laud_enemy, test_laud_ships[other]);
    laud_attack_event(event, test_laud_enemy, test_laud_ships[1]);
    laud_attack_event(event, test_laud_enemy, test_laud_npc);
    assert(test_laud_alerts == 5 && test_laud_sounds == 4 && test_laud_events == 8);
    test_laud_listener_guards(k, other, event);
}

static void test_local_audio_alert(void) {
    const uint32_t active_was = stats.active, slot_was = stats.slot;
    const unsigned scope_was = pstk_scope_slot;
    unsigned char *const p1_was = pslot_p1;
    static pslot_slot slots_was[PILOT_SLOTS + 1];
    memcpy(slots_was, pslots, sizeof(pslots));
    const int on_was = laud_on, alert_was = laud_alert_on;
    laud_reset();
    laud_on = 1;
    laud_alert_on = 1;
    stats.active = 1;
    pstk_scope_slot = 0;
    memset(&laud_fn, 0, sizeof(laud_fn));
    memset(&laud_attacks, 0, sizeof(laud_attacks));
    laud_fn.sound = test_laud_sound;
    laud_attacks.alert = test_laud_alert;
    laud_attacks.event = test_laud_event;
    laud_attacks.pilot = test_laud_pilot;
    laud_now_test = test_laud_now;
    memset(test_laud_players, 0, sizeof(test_laud_players));
    memset(test_laud_pilot_of, 0, sizeof(test_laud_pilot_of));
    pslot_p1 = test_laud_players[1];
    test_laud_pilot_of[1] = test_laud_players[1];   /* player 1's ship: X4's player in its post */
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        memset(&pslots[k], 0, sizeof(pslots[k]));
        pslots[k].player = test_laud_players[k];
        pslots[k].ship = test_laud_ships[k];
        pslots[k].seated = 1;
        test_laud_pilot_of[k] =
                test_laud_npc;   /* slot k's ship outside its scope: the hull's NPC in the posts, not P_k */
    }
    test_laud_sound_routing();
    test_laud_listener(3);
    test_laud_listener(PILOT_SLOTS);
    {
        char row[320];
        stats.slot = 3;
        assert(laud_status(row, sizeof(row)) && strstr(row, " alert=1/"));
    }
    laud_now_test = NULL;
    memset(&laud_fn, 0, sizeof(laud_fn));
    memset(&laud_attacks, 0, sizeof(laud_attacks));
    laud_reset();
    laud_on = on_was;
    laud_alert_on = alert_was;
    stats.active = active_was;
    stats.slot = slot_was;
    pstk_scope_slot = scope_was;
    pslot_p1 = p1_was;
    memcpy(pslots, slots_was, sizeof(pslots));
    puts("local audio alert: listener scope, cooldown, unwind and forwarding PASS");
}
