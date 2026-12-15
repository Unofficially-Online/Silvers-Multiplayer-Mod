/* The two setup calls and the turn share a page. Check all setup pins before installation.
 * The turn is optional. Only restore bytes still belonging to this hook. */
#define CVO_SETUP 0x117ae90u            /* the setup: (manager, char again) */
#define CVO_CHOOSER 0x117ada0u          /* its mode chooser, called first (at +0x31) */
#define CVO_CHOOSER_CALL 0x117aec1u
#define CVO_MODE_FIELD 0x1b8u
static const unsigned cvo_mode_sites[2] = {0x1179ff9u,
                                           0x1176213u};   /* the start's call, the change of actor's call */
typedef void (*cvo_setup_fn)(void *, char);
/* Setup and teardown each redirect two original calls to a single entry on the same page. */
typedef struct {
    unsigned char patched[2][5];
    int installed[2];
} cvo_call_pair;
static struct {
    unsigned char *page;
    cvo_call_pair setup;
    int last;
    unsigned owner;
    volatile LONG64 calls, scoped, inside, unscoped;
} cvo_mode = {.last = -1};
#define cvo_mode_page cvo_mode.page
#define cvo_mode_installed cvo_mode.setup.installed
#define cvo_mode_last cvo_mode.last
#define cvo_mode_owner cvo_mode.owner
#define cvo_mode_calls cvo_mode.calls
#define cvo_mode_scoped cvo_mode.scoped
#define cvo_mode_inside cvo_mode.inside
#define cvo_mode_unscoped cvo_mode.unscoped
/* During setup a guest's position in the room determines which way the speaker turns. */
#define CVO_TURN_SITE 0x117b156u        /* the setup's call of Camera::GetOffset */
#define CVO_CAMERA_OFFSET 0x97a300u
#define CVO_GTR 0x3db8a0u /* U::Component::GetTransformRelativeTo(component, inout, time, space, flag) */
typedef void (*cvo_offset_fn)(void *camera, float *out, double time, void *space);
typedef void (*cvo_gtr_fn)(void *component, float *inout, double time, void *space, unsigned char flag);
static struct {
    unsigned slot;
    unsigned char patched[5];
    int installed;
    volatile LONG64 ours, x4, failed;
    float last[2];
} cvo_turn;
#define cvo_turn_slot cvo_turn.slot
#define cvo_turn_patched cvo_turn.patched
#define cvo_turn_installed cvo_turn.installed
#define cvo_turn_ours cvo_turn.ours
#define cvo_turn_x4 cvo_turn.x4
#define cvo_turn_failed cvo_turn.failed
#define cvo_turn_last cvo_turn.last
static void cvo_turn_offset(void *camera, float *out, double time, void *space) {
    const unsigned k = cvo_turn_slot;
    if (k >= 2 && k <= PILOT_SLOTS && space && out && GetCurrentThreadId() == ui_thread) {
        unsigned char *player = pslots[k].player;
        if (player) {
            ((cvo_gtr_fn)X4P(CVO_GTR))(player, out, time, space, 0);
            cvo_turn_last[0] = out[0];
            cvo_turn_last[1] = out[2];
            InterlockedIncrement64(&cvo_turn_ours);
            return;
        }
        InterlockedIncrement64(&cvo_turn_failed);
    }
    InterlockedIncrement64(&cvo_turn_x4);
    ((cvo_offset_fn)X4P(CVO_CAMERA_OFFSET))(camera, out, time, space);
}
enum {
    CVO_CALL = 0xe8,
    CVO_PAD = 0xcc
};
static int cvo_rel_call(unsigned site, unsigned target, unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)X4P(target) - (intptr_t)(X4P(site) + 5));
    out[0] = CVO_CALL;
    memcpy(out + 1, &rel, 4);
    return 1;
}
static int cvo_pair_pins(const unsigned sites[2], unsigned target) {
    unsigned char want[5];
    for (unsigned i = 0; i < 2; ++i) {
        cvo_rel_call(sites[i], target, want);
        if (memcmp(X4P(sites[i]), want, sizeof(want))) {
            return 0;
        }
    }
    return 1;
}
static int cvo_pair_reach(const unsigned sites[2], unsigned offset, int32_t rel[2]) {
    for (unsigned i = 0; i < 2; ++i) {
        const intptr_t d = (intptr_t)(cvo_mode_page + offset) - (intptr_t)(X4P(sites[i]) + 5);
        if (d <= INT32_MIN + 65536 || d >= INT32_MAX - 65536) {
            return 0;
        }
        rel[i] = (int32_t)d;
    }
    return 1;
}
static int cvo_pair_install(cvo_call_pair *pair, const unsigned sites[2], unsigned target,
                            const int32_t rel[2]) {
    for (unsigned i = 0; i < 2; ++i) {
        unsigned char original[5];
        cvo_rel_call(sites[i], target, original);
        pair->patched[i][0] = original[0];
        memcpy(pair->patched[i] + 1, &rel[i], sizeof(rel[i]));
        pair->installed[i] = pview_cas(sites[i], original, pair->patched[i], 5);
    }
    return pair->installed[0] && pair->installed[1];
}
static void cvo_pair_restore(cvo_call_pair *pair, const unsigned sites[2], unsigned target) {
    for (unsigned i = 0; i < 2; ++i) {
        if (pair->installed[i]) {
            unsigned char original[5];
            cvo_rel_call(sites[i], target, original);
            if (pview_cas(sites[i], pair->patched[i], original, 5)) {
                pair->installed[i] = 0;
            }
        }
    }
}
static int cvo_pair_intact(const cvo_call_pair *pair, const unsigned sites[2]) {
    for (unsigned i = 0; i < 2; ++i) {
        if (pair->installed[i] && memcmp(X4P(sites[i]), pair->patched[i], 5)) {
            return 0;
        }
    }
    return 1;
}
static int cvo_mode_pins(void) {
    unsigned char want[5];
    cvo_rel_call(CVO_CHOOSER_CALL, CVO_CHOOSER, want);
    return cvo_pair_pins(cvo_mode_sites, CVO_SETUP) && !memcmp(X4P(CVO_CHOOSER_CALL), want, 5);
}
