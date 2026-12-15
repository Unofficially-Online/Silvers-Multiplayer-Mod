/* Audio event and notification entry points, checked on both supported images before arming. */
#define LAUD_PAGE_ALERT 0x100u
#define LAUD_PAGE_ATTACK 0x140u
#define LAUD_PAGE_USED 0x180u
#define LAUD_ALERT_FN 0x706860u /* Check that the player receives this event through the expected slot. */
#define LAUD_ALERT_FN_SIZE 0x171u
#define LAUD_ALERT_FN_SHA "1e6abe310eb9bfdf727c26e201c1218342dcd8376d12bf1d9c14a1323aaec620"
#define LAUD_ALERT_SOUND 0x706980u
#define LAUD_ALERT_PLAYER 0x706883u
#define LAUD_ALERT_EMITTER 0x706967u
#define LAUD_ALERT_COOLDOWN 0x69a8u
#define LAUD_ATTACK_FN 0xb8c700u
#define LAUD_ATTACK_FN_SIZE 0x258u
#define LAUD_ATTACK_FN_SHA "5588d44ba44f4c459a10a1180e7a083062d5b4ed37d2e4b742fc737595e47dc4"
#define LAUD_ATTACK_SITE 0xb8c816u
#define LAUD_ATTACK_EVENT 0x9c8600u /* the AttackStartedEvent's constructor */
#define LAUD_ATTACK_EVENT_SIZE 0x40u
#define LAUD_ATTACK_EVENT_SHA "8fe8befa49b790dcb0b2391c5aa1f9a44b3dc3cd8458e6bd510d12ee1c9cbd9d"
#define LAUD_PILOT 0x44f940u
#define LAUD_PILOT_SIZE 0x94u
#define LAUD_PILOT_SHA "f922485fcf82fd6b1be30695a163a63a2d1b2658e8ab53e262a0db06dce402ed"
#define LAUD_TLS_TIME 0x300u /* the thread's game time in X4's thread block */
static const unsigned char laud_alert_player_bytes[3] = {0x48, 0x8b, 0xf9};
static const unsigned char laud_alert_emitter_bytes[3] = {0x45, 0x33, 0xc9};
static const unsigned char laud_alert_stub[3] = {0x49, 0x89, 0xf9};
static const unsigned char laud_attack_args[9] = {0x4c, 0x8b, 0xc3, 0x48, 0x8b, 0xd7, 0x48, 0x8b, 0xc8};
typedef void (*laud_alert_fn)(void *player, void *source, double now);
typedef void *(*laud_event_fn)(void *event, void *attacker, void *target);
typedef void **(*laud_pilot_fn)(const void *object, void **out);
static struct {
    laud_alert_fn alert;
    laud_event_fn event;
    laud_pilot_fn pilot;
} laud_attacks;
static unsigned char laud_alert_original[5], laud_alert_patched[5], laud_attack_original[5],
        laud_attack_patched[5];
static double laud_alert_next[PILOT_SLOTS + 1];

static int laud_alert_pins(void) {

    if (!hash_ok(X4P(LAUD_ALERT_FN), LAUD_ALERT_FN_SIZE, LAUD_ALERT_FN_SHA) ||
        !laud_call_pin(LAUD_ALERT_SOUND + 5u, LAUD_SOUND) ||
        memcmp(X4P(LAUD_ALERT_PLAYER), laud_alert_player_bytes, 3) ||
        memcmp(X4P(LAUD_ALERT_EMITTER), laud_alert_emitter_bytes, 3)) {
        pin_failed_rva = LAUD_ALERT_FN;
        return 0;
    }
    if (!hash_ok(X4P(LAUD_ATTACK_FN), LAUD_ATTACK_FN_SIZE, LAUD_ATTACK_FN_SHA) ||
        !laud_call_pin(LAUD_ATTACK_SITE + 5u, LAUD_ATTACK_EVENT) ||
        memcmp(X4P(LAUD_ATTACK_SITE - 9u), laud_attack_args, 9)) {
        pin_failed_rva = LAUD_ATTACK_FN;
        return 0;
    }
    if (!hash_ok(X4P(LAUD_ATTACK_EVENT), LAUD_ATTACK_EVENT_SIZE, LAUD_ATTACK_EVENT_SHA)) {
        pin_failed_rva = LAUD_ATTACK_EVENT;
        return 0;
    }
    if (!hash_ok(X4P(LAUD_PILOT), LAUD_PILOT_SIZE, LAUD_PILOT_SHA)) {
        pin_failed_rva = LAUD_PILOT;
        return 0;
    }
    if (((LAUD_ALERT_SOUND + 4u) & ~15u) != (LAUD_ALERT_SOUND & ~15u) ||
        ((LAUD_ATTACK_SITE + 4u) & ~15u) != (LAUD_ATTACK_SITE & ~15u)) {
        return 0;
    }
    laud_attacks.alert = (laud_alert_fn)(void *)(X4P(LAUD_ALERT_FN));
    laud_attacks.event = (laud_event_fn)(void *)(X4P(LAUD_ATTACK_EVENT));
    laud_attacks.pilot = (laud_pilot_fn)(void *)(X4P(LAUD_PILOT));
    return 1;
}

static int laud_alert_sites_hold(void) {
    return !memcmp(X4B(pnat_base, LAUD_ALERT_SOUND), laud_alert_patched, 5) &&
           !memcmp(X4B(pnat_base, LAUD_ATTACK_SITE), laud_attack_patched, 5);
}

static int laud_alert_restore(void) {
    int clean = 1;
    if (!memcmp(X4B(pnat_base, LAUD_ATTACK_SITE), laud_attack_patched, 5)) {
        clean &= pview_cas(LAUD_ATTACK_SITE, laud_attack_patched, laud_attack_original, 5);
    }
    if (!memcmp(X4B(pnat_base, LAUD_ALERT_SOUND), laud_alert_patched, 5)) {
        clean &= pview_cas(LAUD_ALERT_SOUND, laud_alert_patched, laud_alert_original, 5);
    }
    return clean;
}

static void laud_alert_reset(void) {
    memset(laud_alert_next, 0, sizeof(laud_alert_next));
}

static int laud_already_piloted(const unsigned char *ship, const unsigned char *player) {
    void *pilot = NULL;
    laud_attacks.pilot(ship, &pilot);
    return pilot == player;
}

/* The cooldown belongs to this client. Lend it to the listener during the call, even on
 * unwind. */
static void laud_call_alert(unsigned k, unsigned char *player, double now) {
    double kept = 0;
    if (!read_local(player + LAUD_ALERT_COOLDOWN, &kept, 8)) {
        return;
    }
    InterlockedIncrement64(&laud_alert_runs);
    memcpy(player + LAUD_ALERT_COOLDOWN, &laud_alert_next[k], 8);
    __try {
        laud_attacks.alert(player, player, now);
        memcpy(&laud_alert_next[k], player + LAUD_ALERT_COOLDOWN, 8);
    } __finally {
        memcpy(player + LAUD_ALERT_COOLDOWN, &kept, 8);
    }
}
