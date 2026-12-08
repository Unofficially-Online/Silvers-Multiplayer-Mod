/* Walk camera: client k's camera hangs on its own walking or seated player's eye, not on slot 1's chain.
 * X4's camera keeps slot 1's chain of movement controllers (seat anchor, head, shakes), which moved client
 * k's world-space UI off the eye: too large, or turning. In the scope the chain comes off or starts after
 * the head link, and goes back at the exit.
 * Turn on: native_gate_pilot_present_walk_camera and _seat_camera (both on by default).
 * Limits: presentation only, this client only; client k's own shots make no shake on its camera yet.
 * History: docs/native/history/pilot_walk_camera.md */

/* How it works.
 * X4's player camera keeps a chain of movement controllers: a seated player's UI anchor and head links,
 * and one link per effect's shake. A walking player has none. On client k X4's player is slot 1's, so the
 * camera keeps slot 1's chain. In the scope the chain's first link is swapped at the entry and back at the
 * exit: a walking slot gets no chain, a seated slot the chain after its head link, and a chain with shakes
 * or over PWCAM_LINKS links comes off whole. No link is written or freed. At the exit the finished shakes
 * are aged out, as X4's render would have done. */

/* Entry points.
 *   pwcam_pins()              gate.pilot_present_walk_camera(on) and _seat_camera(on) in
 *                             players/slots/pilot_present/pilot_present_lua.h: the probe, before
 *                             gate.pilot_present
 *   pwcam_enter(camera, s)    players/slots/pilot_present.h pres_enter, frame thread, after the eye's pose
 *   pwcam_leave()             pres_leave, frame thread, at the scope's exit; ages the shakes
 *   pwcam_reset()             pilot_present's arming
 *   pwcam_status(out, size)   pilot_present: a fragment of the PILOT_INPUTS present row */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_present_walk_camera   on by default: a walking slot's camera without slot 1's chain
 *   native_gate_pilot_present_seat_camera   on by default: a seated slot's camera without the head link
 *   Stop reason: none; a chain that is not ours at the exit is counted (lost) and stays X4's.
 *   Status: pwcam_status, a fragment of the present row; tools parse its keys. */

/* ---- X4's camera chain ---- */

#define PWCAM_CHAIN 0x20u /* Camera: its movement controller chain */
#define PWCAM_NEXT 0x80u /* a controller: the next link (9828a0) */
/* the walk's bound: a loop guard (X4's seated chain: 2 links, plus a shake per effect) */
#define PWCAM_LINKS 64u
#define PWCAM_UIANCHOR_VTABLE 0x2b34cb0u /* U::UIAnchorCameraMovementController (class 0xc) */
#define PWCAM_HEAD_VTABLE 0x2bae898u /* U::CockpitHeadCameraMovementController (class 7) */
/* U::ShakingCameraMovementController: an effect's shake (made at 0xd651b9) */
#define PWCAM_SHAKE_VTABLE 0x2bae680u
#define PWCAM_SHAKE_ISA 0x977b20u /* its IsOfClass */
#define PWCAM_ISA_SLOT 3u /* vtable +0x18: IsOfClass */
#define PWCAM_POSE_SLOT 6u /* vtable +0x30: the pose (CameraMovementController 986a10) */
#define PWCAM_POSE_FN 0x986a10u
#define PWCAM_FINISHED_SLOT 54u /* vtable +0x1b0: over at the frame's time (the render's test, 0x983186) */
#define PWCAM_SHAKE_FINISHED 0x977bf0u /* the shake's: its curve (+0x98) at TLS+0x300 */
#define PWCAM_NEVER 0xb38c0u /* the head's and the UI anchor's: xor al,al / ret */
#define PWCAM_DETACH 0x675f50u /* a link off (its owner told), freed with free=1; returns its next */
#define PWCAM_AGE_LINKS 4096u /* the ageing walk's bound: a loop guard */
static const struct {
    unsigned rva, size;
    const char *sha;
} pwcam_pin_table[] = {
        {0x97a300u, 0x1d0u,
         "917a4cccca3ee8fb79c3b118ecfa6c2741423b2c097b21402f420f56abe5729e"}, /* Camera::GetOffset: the chain's test */
        {0x97c140u, 0x1f4u,
         "94efbaaf5b7548c876d7e17596cca2682403186e105f242bd7c4e2a7e8974089"}, /* the camera's zoom */
        {0x9828a0u, 0x70u,
         "651d156fc90ec1c2f7ca9880b980ef0f3406571dc7f4de6a023d20c9d0632272"}, /* a link unlinked (+0x20, +0x80) */
        {0xd89840u, 0x7fu,
         "468d2289030d02b2d7eab8859fc95d1da1540840de540623458f6eee266d4f07"}, /* the class 7 link at a PlayerController's end */
        {0x70eaa0u, 0x6au,
         "aa7e69d816c8b34b9f316a55e55d612ff848e6e999ab36bcfd31413e97697d6d"}, /* an AnimationCameraController on the chain */
        {0xd7d2e0u, 0x84u,
         "bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"}, /* seated: a control position or class 6 */
        {0x6f7d90u, 0x1bu,
         "74b3c12ed261ee88a9028dd909f60194012cea9f2291e921e726f2e1758d662a"}, /* class 0xc's IsOfClass */
        {0x9778e0u, 0x1bu,
         "df61489cf196cab0497d8707664da8785fd601151084783f7fdd187f75b444c1"}, /* class 7's IsOfClass */
        {0xd83220u, 0xfdu,
         "53a8b16b72bb867d2eb6a54d59ea18a15bd1c623533de2237c6418a550c10582"}, /* a seated head: +0x590, then the chain */
        {0x574ef0u, 0x374u,
         "53298edf586526542c5be1645cf4d32b60fa9f25a6c08adc5f8726180f4612f2"}, /* the HUD scene: the seat's anchor */
        {PWCAM_SHAKE_ISA, 0x1bu,
         "6aac676a9db96e40818779b388e21a2e868c7af92042ac5431ec42acdb0106a1"}, /* the shake's IsOfClass */
        {0x983160u, 0x90u,
         "836356ec10902976037a4402f802f874550010331b092157fc964c0b7223c9db"}, /* the render: finished links off */
        {PWCAM_SHAKE_FINISHED, 0x31u,
         "18eb296b3f5dd510b23acaea0d13fc7802954915caa388dd8cbd16b89a3bd950"}, /* the shake: over? */
        {PWCAM_DETACH, 0x40u,
         "2b59b63ab1e14d481156a4b77b64e4dfc3a5168e2a1fa91e553393fa31f2e39a"}}; /* a link off and freed */
#define PWCAM_PIN_COUNT (sizeof(pwcam_pin_table) / sizeof(*pwcam_pin_table))

/* ---- State ---- */

/* Switches, set by the Lua arming on the UI thread: armed on a client of slot 2..N, and asked. */
static int pwcam_on, pwcam_asked;
static int pwcam_seat_on, pwcam_seat_asked;
static const void *pwcam_vtables[3]; /* the image's vtables (UI anchor, head, shake), or a test's */
/* The open scope (frame thread): the camera, X4's chain, what the scope put there. */
static unsigned char *pwcam_camera, *pwcam_saved, *pwcam_put;
static int pwcam_open;
static unsigned pwcam_other_vtable; /* the last unknown link's vtable, for the status */
/* Counters of the status (frame thread, interlocked). */
static volatile LONG64 pwcam_scopes, pwcam_other, pwcam_lost, pwcam_seat_scopes, pwcam_seat_whole,
        pwcam_seat_shake, pwcam_long;
typedef void *(*pwcam_detach_fn)(void *link, unsigned char free);
typedef unsigned char (*pwcam_finished_fn)(void *link);
static pwcam_detach_fn pwcam_detach; /* X4's link detach, or a test's; NULL: no ageing */
static int pwcam_age_stopped; /* after a fault in it */
static volatile LONG64 pwcam_aged, pwcam_age_faults;

/* ---- Pins ---- */

/* The pins and the vtables' slots as X4 has them; 1 = usable. fpc_base patches one pinned function, so its
 * pin hash sees X4's own bytes there. */
static int fpcb_pin_hash(const unsigned char *base, unsigned rva, unsigned size,
                         const char *sha); /* players/camera/fpc_base.h */
static int pwcam_pins(void) {
    for (unsigned i = 0; i < PWCAM_PIN_COUNT; i++) {
        if (!fpcb_pin_hash(image, pwcam_pin_table[i].rva, pwcam_pin_table[i].size, pwcam_pin_table[i].sha)) {
            pin_failed_rva = pwcam_pin_table[i].rva;
            return 0;
        }
    }
    void *const *a = (void *const *)(X4P(PWCAM_UIANCHOR_VTABLE)),
                *const *h = (void *const *)(X4P(PWCAM_HEAD_VTABLE)),
                *const *k = (void *const *)(X4P(PWCAM_SHAKE_VTABLE));
    if (a[PWCAM_ISA_SLOT] != (void *)(X4P(0x6f7d90u)) || h[PWCAM_ISA_SLOT] != (void *)(X4P(0x9778e0u)) ||
        k[PWCAM_ISA_SLOT] != (void *)(X4P(PWCAM_SHAKE_ISA)) ||
        a[PWCAM_POSE_SLOT] != (void *)(X4P(PWCAM_POSE_FN)) ||
        h[PWCAM_POSE_SLOT] != (void *)(X4P(PWCAM_POSE_FN)) ||
        k[PWCAM_POSE_SLOT] != (void *)(X4P(PWCAM_POSE_FN))) {
        pin_failed_rva = PWCAM_UIANCHOR_VTABLE;
        return 0;
    }
    static const unsigned char never[] = {0x32, 0xc0, 0xc3};
    if (a[PWCAM_FINISHED_SLOT] != (void *)(X4P(PWCAM_NEVER)) ||
        h[PWCAM_FINISHED_SLOT] != (void *)(X4P(PWCAM_NEVER)) ||
        k[PWCAM_FINISHED_SLOT] != (void *)(X4P(PWCAM_SHAKE_FINISHED)) ||
        memcmp(X4P(PWCAM_NEVER), never, sizeof(never))) {
        pin_failed_rva = PWCAM_SHAKE_VTABLE;
        return 0;
    }
    pwcam_detach = (pwcam_detach_fn)(void *)(X4P(PWCAM_DETACH));
    pwcam_vtables[0] = X4P(PWCAM_UIANCHOR_VTABLE);
    pwcam_vtables[1] = X4P(PWCAM_HEAD_VTABLE);
    pwcam_vtables[2] = X4P(PWCAM_SHAKE_VTABLE);
    return 1;
}

/* ---- Reading the chain ---- */

/* 1 when every link is a UI anchor, head or shake link; else 0, with the first other vtable in *other.
 * *shake: a shaking link is on it. *longer: more than PWCAM_LINKS links (or a loop), all of those classes. */
static int pwcam_seated_chain(unsigned char *head, const void **other, int *shake, int *longer) {
    unsigned char *link = head;
    *shake = 0;
    *longer = 0;
    for (unsigned n = 0; link && n < PWCAM_LINKS; n++) {
        void *vt = NULL;
        if (!read_local(link, &vt, 8) || (vt != pwcam_vtables[0] && vt != pwcam_vtables[1] &&
                                          (!pwcam_vtables[2] || vt != pwcam_vtables[2]))) {
            *other = vt;
            return 0;
        }
        if (pwcam_vtables[2] && vt == pwcam_vtables[2]) {
            *shake = 1;
        }
        if (!read_local(link + PWCAM_NEXT, &link, 8)) {
            *other = NULL;
            return 0;
        }
    }
    if (link) {
        *longer = 1; /* on client k a long chain comes off whole: its shakes would land on the UI */
    }
    return 1;
}
/* The head link's place on the chain: 0 the first, 1.. later, -1 none. */
static int pwcam_head_at(unsigned char *head) {
    unsigned char *link = head, *next = NULL;
    for (int n = 0; link && n < (int)PWCAM_LINKS; n++) {
        void *vt = NULL;
        if (!read_local(link, &vt, 8) || !read_local(link + PWCAM_NEXT, &next, 8)) {
            return -1;
        }
        if (vt == pwcam_vtables[1]) {
            return n;
        }
        link = next;
    }
    return -1;
}

/* ---- Scope entry ---- */

/* In pres_enter, with the eye's pose in place: a walking slot's camera without slot 1's chain, a seated
 * slot's without the head link. */
static void pwcam_enter(unsigned char *camera, const pslot_slot *s) {
    pwcam_open = 0;
    const int walk = pwcam_on && s->walking && peye_walk_fpc, seat = !walk && pwcam_seat_on && peye_seat_mode;
    if (!camera || !peye_published || !(walk || seat)) {
        return;
    }
    unsigned char *head = *(unsigned char *volatile *)(camera + PWCAM_CHAIN), *put = NULL;
    const void *other = NULL;
    int shake = 0, longer = 0;
    if (!head) {
        return; /* nothing to take off */
    }
    if (!pwcam_seated_chain(head, &other, &shake, &longer)) {
        InterlockedIncrement64(&pwcam_other);
        pwcam_other_vtable = other && image && (const unsigned char *)other >= image
                                     ? (unsigned)(X4R((const unsigned char *)other))
                                     : 0;
        return;
    }
    const int whole = shake || longer; /* a shake or a long chain on a seated chain: the whole chain off */
    const int at = seat && !whole ? pwcam_head_at(head) : 0;
    if (at < 0) {
        return; /* seated without a head link or a shake: no head movement to keep off the UI */
    }
    if (seat && !whole && !at && !read_local(head + PWCAM_NEXT, &put, 8)) {
        return; /* the head first: the chain from its next link */
    }
    if (InterlockedCompareExchangePointer((void *volatile *)(camera + PWCAM_CHAIN), put, head) != head) {
        return;
    }
    pwcam_camera = camera;
    pwcam_saved = head;
    pwcam_put = put;
    pwcam_open = 1;
    InterlockedIncrement64(longer  ? &pwcam_long
                           : !seat ? &pwcam_scopes
                           : shake ? &pwcam_seat_shake
                           : at    ? &pwcam_seat_whole
                                   : &pwcam_seat_scopes);
}

/* ---- Ageing the shakes ---- */

/* With X4's chain back: what the camera's render does first, for the shaking links: a finished one off.
 * A fault stops the ageing for the session. */
static void pwcam_age(unsigned char *camera) {
    if (!pwcam_detach || pwcam_age_stopped || !pwcam_vtables[2]) {
        return;
    }
    __try {
        unsigned char *link = *(unsigned char *volatile *)(camera + PWCAM_CHAIN);
        for (unsigned n = 0; link && n < PWCAM_AGE_LINKS; n++) {
            void *const *vt = NULL;
            unsigned char *next = NULL;
            if (!read_local(link, &vt, 8) || !read_local(link + PWCAM_NEXT, &next, 8)) {
                return;
            }
            if ((const void *)vt == pwcam_vtables[2] && ((pwcam_finished_fn)vt[PWCAM_FINISHED_SLOT])(link)) {
                unsigned char *volatile *at = (unsigned char *volatile *)(camera + PWCAM_CHAIN);
                for (unsigned m = 0; *at && *at != link && m < PWCAM_AGE_LINKS; m++) {
                    at = (unsigned char *volatile *)(*at + PWCAM_NEXT);
                }
                if (*at != link) {
                    return; /* not on the chain any more */
                }
                *at = (unsigned char *)pwcam_detach(link,
                                                    1); /* as the render: the next link where this one was */
                InterlockedIncrement64(&pwcam_aged);
                link = *at;
                continue;
            }
            link = next;
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        pwcam_age_stopped = 1;
        InterlockedIncrement64(&pwcam_age_faults);
    }
}

/* ---- Scope exit ---- */

/* In pres_leave: slot 1's chain back where X4 keeps it. A value X4 wrote in the scope stays: lost. */
static void pwcam_leave(void) {
    if (!pwcam_open) {
        return;
    }
    pwcam_open = 0;
    if (InterlockedCompareExchangePointer((void *volatile *)(pwcam_camera + PWCAM_CHAIN), pwcam_saved,
                                          pwcam_put) != pwcam_put) {
        InterlockedIncrement64(&pwcam_lost);
        return;
    }
    pwcam_age(pwcam_camera); /* the render ran without the chain: its shakes' age now */
}

/* ---- Reset and status ---- */

static void pwcam_reset(void) {
    pwcam_open = 0;
    pwcam_camera = pwcam_saved = pwcam_put = NULL;
    pwcam_scopes = pwcam_other = pwcam_lost = pwcam_seat_scopes = pwcam_seat_whole = pwcam_seat_shake =
            pwcam_long = 0;
    pwcam_other_vtable = 0;
    pwcam_aged = pwcam_age_faults = 0;
    pwcam_age_stopped = 0;
}
static int pwcam_status(char *out, size_t capacity) {
    status_row row = status_continue(out, capacity);
    status_key(&row, "walk_cam");
    status_append_int(&row, pwcam_on);
    status_append_text(&row, "/");
    status_append_i64(&row, pwcam_scopes);
    status_append_text(&row, "/");
    status_append_i64(&row, pwcam_other);
    status_append_text(&row, "/");
    status_append_i64(&row, pwcam_lost);
    if (pwcam_other_vtable) {
        status_append_text(&row, "/");
        status_append_hex(&row, pwcam_other_vtable);
    }
    status_key(&row, "seat_cam");
    status_append_int(&row, pwcam_seat_on);
    status_append_text(&row, "/");
    status_append_i64(&row, pwcam_seat_scopes);
    status_append_text(&row, "/");
    status_append_i64(&row, pwcam_seat_whole);
    status_append_text(&row, "/");
    status_append_i64(&row, pwcam_seat_shake);
    status_append_text(&row, "/");
    status_append_i64(&row, pwcam_long);
    status_key(&row, "cam_aged");
    status_append_i64(&row, pwcam_aged);
    status_append_text(&row, "/");
    status_append_i64(&row, pwcam_age_faults);
    return status_end(&row);
}
