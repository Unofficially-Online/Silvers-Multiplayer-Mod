/* Player sound fixtures for X4's computer, cue lookup, warning emitter and hazard timer. */
static unsigned char tpsnd_p1[0x80], tpsnd_p[2][0x80], tpsnd_child[2][0x80], tpsnd_grandchild[2][0x80],
        tpsnd_other[0x80];
static unsigned char tpsnd_computer[3][0x40]; /* the ship computers of players 1, 2, 3 */
static void *tpsnd_computer_of(void *player, void **out) {
    *out = player == tpsnd_p1     ? tpsnd_computer[0]
           : player == tpsnd_p[0] ? tpsnd_computer[1]
           : player == tpsnd_p[1] ? tpsnd_computer[2]
                                  : NULL;
    return out;
}
static unsigned tpsnd_cue_calls, tpsnd_cue_slot[4];
static void *tpsnd_cue_source[4];
static unsigned tpsnd_event_type(void *event) {
    (void)event;
    return 91u;
}
static void tpsnd_cue(void *cue, void *source, double now, unsigned type, void *event) {
    (void)cue;
    (void)event;
    assert(type == 91u && now == 7.0);
    if (tpsnd_cue_calls < 4) {
        tpsnd_cue_source[tpsnd_cue_calls] = source;
        tpsnd_cue_slot[tpsnd_cue_calls] = pvehk_forward_slot;
    }
    ++tpsnd_cue_calls;
}
static unsigned char tpsnd_entry[0x18];
static unsigned char *tpsnd_lookup_source;
static unsigned char *tpsnd_lookup(void *source, unsigned type) {
    assert(type == 91u);
    tpsnd_lookup_source = source;
    return tpsnd_entry;
}
static unsigned tpsnd_owner(const unsigned char *cue) {
    (void)cue;
    return 0;
}
static unsigned tpsnd_posts;
/* slot 8's player and computer (the player update's signals, #88: any slot) */
static unsigned char tpsnd_p8[0x80], tpsnd_computer8[0x40];
static void *tpsnd_computer_of8(void *player, void **out) {
    return player == tpsnd_p8 ? (*out = tpsnd_computer8, out) : tpsnd_computer_of(player, out);
}
static uintptr_t tpsnd_post(void *source, void *event, double time, unsigned char immediate) {
    assert(source == tpsnd_computer[2] && event && time == 7.0 && immediate == 1);
    ++tpsnd_posts;
    return 0x55;
}
/* A warning during a player update uses that player's sound interface. Capture every
 * argument so the test can detect changes to the rest of the call. */
static void *tpsnd_click_emitter;
static int tpsnd_click_calls, tpsnd_click_args_ok;
static uintptr_t tpsnd_click_sound(void *manager, void *sound, void *emitter, void *r9, void *a5, void *a6,
                                   int a7, float a8, float a9, short a10, double a11, int a12, void *a13,
                                   void *a14) {
    ++tpsnd_click_calls;
    tpsnd_click_emitter = emitter;
    tpsnd_click_args_ok = manager == (void *)0x1111 && sound == (void *)0x2222 && r9 == (void *)0x4444 &&
                          a5 == (void *)0x5555 && a6 == (void *)0x6666 && a7 == 7 && a8 == 8.5f &&
                          a9 == 9.25f && a10 == (short)-10 && a11 == 11.125 && a12 == 0x11 &&
                          a13 == (void *)0x1313 && a14 == (void *)0x1414;
    return 0x77;
}
/* The synthetic hazard timer drives each player on four clients with different real-time bases.
 * The sound is local. Every client still consumes the draw after it at the same step. */
static struct {
    unsigned char *players[4], *nearby;
    unsigned draws[4];
} tpsnd_hazard;
static const unsigned tpsnd_slots[4] = {1, 2, 3, 8};

static void tpsnd_hazard_move(void *self) {
    unsigned char *p = self;
    double due, interval, click;
    const double real = test_hzc_real;
    memcpy(&due, p + HZC_DUE, 8);
    if (real > due) {
        interval = p == tpsnd_hazard.nearby ? 0.5 : -1.0;
        memcpy(p + HZC_INTERVAL, &interval, 8);
        due = real + 1.0;
        memcpy(p + HZC_DUE, &due, 8);
    }
    memcpy(&interval, p + HZC_INTERVAL, 8);
    memcpy(&click, p + HZC_CLICK_DUE, 8);
    if (interval > -0.9999 && real > click) {
        (void)pvehk_hazard_click(NULL, NULL, pslot_p1 + PVEHK_PLAYER_SOUND_INTERFACE, NULL, NULL, NULL, 0,
                                 1.0f, 1.0f, 0, 0.0, 0, NULL, NULL);
        click = real + 0.25;
        memcpy(p + HZC_CLICK_DUE, &click, 8);
        for (unsigned i = 0; i < 4; i++) {
            if (tpsnd_hazard.players[i] == p) {
                assert(stats.issued == 60 + 30 * tpsnd_hazard.draws[i]);
                ++tpsnd_hazard.draws[i];
            }
        }
    }
}
