/* View cameras: the cameras of the simulation's own cutscenes count as viewers on every client.
 * Without it a comm call filmed a bare hull: view points have no camera, so nothing raised the ship.
 * A shot noted at its attention call becomes a stand-in camera at the next latch, anchored where X4's is.
 * Turn on: native_gate_view_cameras and native_gate_view_cameras_animated = true; on in every session.
 * Limits: a player who joins during a call has none of its cameras until the call ends.
 * History: docs/native/history/view_cameras.md */

/* How it works.
 * A cutscene shot's update and end call SetAttention on its target. The view triggers refuse those calls,
 * and vcam_note records the shot, read from the frame register of the call site by unwinding. At the next
 * latch, the same tick on every client, each noted shot of a simulation cutscene becomes a stand-in camera
 * record on the view page, listed in the stand-in universe's camera list; ended shots leave it. A stand-in
 * is X4's camera object in miniature: its vtable, its anchor and its active byte. */

/* Entry points (callers in core/gate.c unless named; the lua_* ones in lua/view_cameras_lua.h).
 * A part of view points by include, under view_lock.
 *   vcam_arm()                lua_view_cameras, after view points and view triggers, before the first tick
 *   vcam_animated_arm()       lua_view_cameras_animated, after vcam_arm
 *   vcam_note(site)           view_points/filters.h, a refused evaluation at a shot's site, X4's shot thread
 *   vcam_latch()              view_points/latch.h, every admitted step on the frame thread
 *   vcam_anchors()            view_points/evaluate.h, before every evaluation while a stand-in is shown
 *   vcam_stop()               view_points/install.h, at the stop
 *   vcam_status(out, size)    lua_view_cameras_status: the VIEW_CAMERAS status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_view_cameras           true (default; needs view points 'players' and view triggers 'block')
 *   native_gate_view_cameras_animated  true (default): animated call cameras as well
 * No stop reason of its own; why= in the status row names a refused arming. */

/* ---- X4's code and data (9.00 addresses; the build table maps later builds) ---- */

#define VCAM_MAX 8u
#define VCAM_PAGE 0x2000u /* the stand-ins on the view page, 0x1000 apart */
#define VCAM_SIZE 0x940u /* a camera object (the shot allocates 0x940) */
#define VCAM_VTABLE 0x2bae0b8u /* the cutscene camera's vtable; the implementations call slot 1 only */
#define VCAM_SLOT1 X4_RVA_STUB_RETURN_TRUE /* mov al,1; ret */
/* the cutscene manager; +0x30 the list of the simulation's cutscenes */
#define VCAM_MANAGER X4_RVA_CUTSCENE_MANAGER_INSTANCE
#define VCAM_MAP X4_RVA_UNIVERSE_ID_MAP
#define VCAM_FIND X4_RVA_UNIVERSE_ID_MAP_FIND
#define VCAM_SITE_END 0x10d5f5bu /* the shot's end: SetAttention(target, 1), the shot in rbx */
#define VCAM_SITE_SHOT 0x10d831au /* a camera shot's update after it made its camera, the shot in r14 */
/* CameraAnimated::vfunc2 0x10e22f0's SetAttention after it made its camera, the shot in r14 */
#define VCAM_SITE_ANIMATED 0x10e2b00u
#define VCAM_ANIMATED_FN 0x10e22f0u
#define VCAM_ANIMATED_SIZE 0x810u /* the update up to the site */
#define VCAM_ANIMATED_SHA "62907da00550d0986a38f9b9e6413dc90483641dfa1727ad349b219f42aa9702"
#define VCAM_LIST_MAX 256u

/* ---- State (under view_lock) ---- */

typedef void *(*vcam_find_fn)(void *, uint64_t, int);
/* A noted shot: written by vcam_note on X4's shot thread, read by the latch. */
typedef struct {
    unsigned char *shot, *cutscene;
    uint64_t id, target;
    int cutscene_id;
    unsigned char used, ended, shown;
} vcam_t;
static vcam_t vcams[VCAM_MAX];
/* Arm and stop: the UI thread. */
static int vcam_armed, vcam_pins_checked, vcam_animated;
static uint64_t vcam_animated_notes;
/* The latch: the frame thread. */
static unsigned vcam_shown; /* stand-ins in the shadow's camera list */
static uint64_t vcam_shown_ids[VCAM_MAX];
static uint64_t vcam_adds, vcam_ends, vcam_dropped, vcam_local, vcam_other, vcam_full, vcam_no_shot,
        vcam_gone, vcam_chains, vcam_peak, vcam_at_camera, vcam_at_target;
static const char *vcam_why = "-";
static unsigned char *vcam_base; /* the image, or a test region */
static vcam_find_fn vcam_find; /* tests replace it */
static void *(*vcam_frame_override)(uint32_t site, int r14); /* tests: the shot in the frame at a site */
static void view_refresh_chain(x4_component object);

/* ---- Pins ---- */

static int vcam_pins(void) {
    if (!vcam_pins_checked) {
        void *slot1 = NULL;
        int ok =
                hash_ok(X4P(0x97a300u), 0x3beu,
                        "1f4e10df76e0f90efd7d31a28830dea4a3de889d8787e9cc054f82b24763f068") && /* camera position */
                hash_ok(X4P(0x10d5f00u), 0x85u,
                        "81bacaef84f062d193923e40c5592bf7803d7ad9c759c9fb6363befcb29825c3") && /* the shot's end */
                hash_ok(X4P(0x10d7f60u), 0x3bau,
                        "458fe887303d402680726b1aee22589433744afdc312659fc9f6f2ee1e190495") && /* a camera shot's update, to its SetAttention */
                hash_ok(X4P(0x1102ae0u), 0x6au,
                        "fafdac4254aebf99734cd9035a8ade695bdd53331af021231d462cb6daef5c10") && /* the shot's target from its ID */
                hash_ok(X4P(VCAM_SLOT1), 3u,
                        "e18aacce29affcdddaa5f641ac1ec12552e0fe9d066e6408941b1792818b8619") &&
                read_local(X4P(VCAM_VTABLE) + 8, &slot1, 8) && slot1 == (void *)(X4P(VCAM_SLOT1));
        vcam_pins_checked = ok ? 1 : -1;
    }
    return vcam_pins_checked == 1;
}

/* ---- Reading a shot ---- */

/* 1: the cutscene is in the manager's list of simulation cutscenes; 2: in its other list; 0: neither. */
static int vcam_listed(const unsigned char *cutscene) {
    unsigned char *manager = NULL;
    if (!cutscene || !read_local(X4B(vcam_base, VCAM_MANAGER), &manager, 8) || !manager) {
        return 0;
    }
    for (unsigned which = 0; which < 2; which++) {
        unsigned char *sentinel = NULL, *node = NULL;
        if (!read_local(manager + (which ? 0x50u : 0x30u), &sentinel, 8) || !sentinel ||
            !read_local(sentinel, &node, 8)) {
            continue;
        }
        for (unsigned steps = 0; node && node != sentinel && steps < VCAM_LIST_MAX; steps++) {
            unsigned char *at = NULL;
            if (!read_local(node + 0x10, &at, 8)) {
                break;
            }
            if (at == cutscene) {
                return (int)which + 1;
            }
            if (!read_local(node, &node, 8)) {
                break;
            }
        }
    }
    return 0;
}
/* A non-volatile register of the image frame that returns to `site`: the shot of the function that asked. */
static void *vcam_frame_register(uint32_t site, int r14) {
    if (vcam_frame_override) {
        return vcam_frame_override(site, r14);
    }
    CONTEXT c;
    RtlCaptureContext(&c);
    for (unsigned i = 0; i < 48 && c.Rip; i++) {
        if (c.Rip == (DWORD64)(uintptr_t)(X4P(site))) {
            return (void *)(uintptr_t)(r14 ? c.R14 : c.Rbx);
        }
        DWORD64 base = 0;
        PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(c.Rip, &base, NULL);
        /* A leaf: its return address is on top. */
        if (!entry) {
            DWORD64 back = 0;
            if (!read_local((void *)(uintptr_t)c.Rsp, &back, 8)) {
                return NULL;
            }
            c.Rip = back;
            c.Rsp += 8;
            continue;
        }
        void *handler = NULL;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, entry, &c, &handler, &establisher, NULL);
    }
    return NULL;
}
/* The component with this ID, through X4's registry; NULL when it is gone. */
static void *vcam_resolve(uint64_t id) {
    void *map = NULL;
    if (!id || !vcam_find || !read_local(X4B(vcam_base, VCAM_MAP), &map, 8) || !map) {
        return NULL;
    }
    return vcam_find(map, id, 4);
}

/* ---- Note ---- */

/* A refused evaluation at one of the shots' sites (under the evaluation's lock): noted for the next latch. */
static void vcam_note(uint32_t site) {
    if (!vcam_armed ||
        (site != VCAM_SITE_END && site != VCAM_SITE_SHOT && !(vcam_animated && site == VCAM_SITE_ANIMATED))) {
        return;
    }
    if (site == VCAM_SITE_ANIMATED) {
        ++vcam_animated_notes;
    }
    unsigned char *shot = vcam_frame_register(site, site != VCAM_SITE_END);
    if (!shot) {
        ++vcam_no_shot;
        return;
    }
    if (site == VCAM_SITE_END) {
        for (unsigned i = 0; i < VCAM_MAX; i++) {
            if (vcams[i].used && vcams[i].shot == shot && !vcams[i].ended) {
                vcams[i].ended = 1;
                ++vcam_ends;
            }
        }
        return;
    }
    unsigned char *owner = NULL, *cutscene = NULL, *camera = NULL, *at = NULL;
    uint64_t id = 0, at_id = 0;
    int cutscene_id = 0;
    if (!read_local(shot + 0x50, &owner, 8) || !owner || !read_local(owner + 0x70, &cutscene, 8) ||
        !cutscene || !read_local(cutscene + 8, &cutscene_id, 4) || !read_local(shot + 0x20, &id, 8) || !id) {
        ++vcam_no_shot;
        return;
    }
    /* Anchor where X4's own camera is (an animated shot's is inside its target): that is what X4 raises from.
     * The target stays as the fallback. */
    if (read_local(shot + 0x18, &camera, 8) && camera && read_local(camera + 0x770, &at, 8) && at &&
        read_local(at + 8, &at_id, 8) && at_id && at_id != id) {
        const uint64_t target = id;
        id = at_id;
        at_id = target;
    } else {
        at_id = 0;
    }
    const int listed = vcam_listed(cutscene);
    if (listed != 1) {
        if (listed) {
            ++vcam_local;
        } else {
            ++vcam_other;
        }
        return;
    }
    vcam_t *e = NULL;
    for (unsigned i = 0; i < VCAM_MAX; i++) {
        if (vcams[i].used && vcams[i].shot == shot && vcams[i].cutscene == cutscene &&
            vcams[i].cutscene_id == cutscene_id) {
            return;
        }
    }
    for (unsigned i = 0; i < VCAM_MAX && !e; i++) {
        if (!vcams[i].used) {
            e = &vcams[i];
        }
    }
    if (!e) {
        ++vcam_full;
        return;
    }
    memset(e, 0, sizeof(*e));
    e->shot = shot;
    e->cutscene = cutscene;
    e->cutscene_id = cutscene_id;
    e->id = id;
    e->target = at_id;
    e->used = 1;
    ++vcam_adds;
}

/* ---- Latch and anchors ---- */

/* Stand-in i's camera record on the view page. */
static unsigned char *vcam_record(unsigned i) {
    return view_page + VCAM_PAGE + i * 0x1000u;
}
/* Before an evaluation that sees the stand-ins: each anchor found again by its ID; gone ones show nothing. */
static void vcam_anchors(void) {
    for (unsigned i = 0; i < vcam_shown; i++) {
        unsigned char *record = vcam_record(i);
        void *anchor = vcam_resolve(vcam_shown_ids[i]);
        memcpy(record + 0x770, &anchor, 8);
        memcpy(record + 0x778, &anchor, 8);
        record[X4_OFF_CAMERA_ACTIVE] = anchor ? 1 : 0;
    }
}
/* The latch (the frame thread, under the lock, every client's same tick): ended and orphaned shots stop,
 * noted ones start; the shadow's camera list is written and every changed anchor's chain recomputed. */
static void vcam_latch(void) {
    if (!vcam_armed || !view_page) {
        return;
    }
    void *changed[VCAM_MAX * 2];
    unsigned n = 0, shown = 0;
    for (unsigned i = 0; i < VCAM_MAX; i++) {
        vcam_t *e = &vcams[i];
        int cutscene_id = 0;
        if (!e->used) {
            continue;
        }
        void *anchor = vcam_resolve(e->id);
        /* First latch: the camera's anchor, else the shot's target. */
        if (!e->shown && e->target) {
            if (anchor) {
                ++vcam_at_camera;
            } else if ((anchor = vcam_resolve(e->target)) != NULL) {
                e->id = e->target;
                ++vcam_at_target;
            }
            e->target = 0;
        } else if (!e->shown) {
            ++vcam_at_target;
        }
        const int alive = !e->ended && vcam_listed(e->cutscene) == 1 &&
                          read_local(e->cutscene + 8, &cutscene_id, 4) && cutscene_id == e->cutscene_id;
        if (!alive || !anchor) {
            if (!e->ended) {
                ++vcam_dropped;
            }
            if (!anchor) {
                ++vcam_gone;
            }
            if (e->shown && anchor && n < VCAM_MAX * 2) {
                changed[n++] = anchor;
            }
            memset(e, 0, sizeof(*e));
            continue;
        }
        if (!e->shown) {
            e->shown = 1;
            if (n < VCAM_MAX * 2) {
                changed[n++] = anchor;
            }
        }
        unsigned char *record = vcam_record(shown);
        void *vtable = X4P(VCAM_VTABLE);
        memset(record, 0, VCAM_SIZE);
        memcpy(record, &vtable, 8);
        vcam_shown_ids[shown] = e->id;
        memcpy(view_page + VIEW_PAGE_SHADOW + 0x2c0 + shown * 8u, &record, 8);
        ++shown;
    }
    for (unsigned i = shown; i < VCAM_MAX; i++) {
        memset(view_page + VIEW_PAGE_SHADOW + 0x2c0 + i * 8u, 0, 8);
    }
    const uint64_t count = shown;
    memcpy(view_page + VIEW_PAGE_SHADOW + 0x3c0, &count, 8);
    vcam_shown = shown;
    if (shown > vcam_peak) {
        vcam_peak = shown;
    }
    vcam_anchors();
    for (unsigned i = 0; i < n; i++) {
        view_refresh_chain(x4_component_from_pointer(changed[i]));
        ++vcam_chains;
    }
}

/* ---- Arm and stop ---- */

/* gate.view_cameras(1): after view points and view triggers, before the first tick. */
static int vcam_arm(void) {
    if (vcam_armed) {
        return stats.active != 0; /* an identical re-arm after a loading-UI reload */
    }
    if (!stats.active || stats.issued || GetCurrentThreadId() != ui_thread) {
        vcam_why = "late_or_thread";
        return 0;
    }
    if (view_mode != VIEW_PLAYERS || !view_installed || !view_page) {
        vcam_why = "view_points";
        return 0;
    }
    if (!vcam_pins()) {
        vcam_why = "pins";
        return 0;
    }
    memset(vcams, 0, sizeof(vcams));
    vcam_shown = 0;
    memset(vcam_shown_ids, 0, sizeof(vcam_shown_ids));
    vcam_adds = vcam_ends = vcam_dropped = vcam_local = vcam_other = vcam_full = vcam_no_shot = vcam_gone =
            vcam_chains = vcam_peak = 0;
    vcam_at_camera = vcam_at_target = 0;
    vcam_base = image;
    vcam_find = (vcam_find_fn)(X4P(VCAM_FIND));
    memset(view_page + VIEW_PAGE_SHADOW + 0x2c0, 0, 0x108);
    vcam_armed = 1;
    vcam_why = "-";
    return 1;
}
/* gate.view_cameras_animated(1): after gate.view_cameras(1), before the first tick; its update pinned. */
static int vcam_animated_arm(void) {
    if (vcam_animated) {
        return 1;
    }
    if (!vcam_armed || stats.issued || GetCurrentThreadId() != ui_thread) {
        vcam_why = "animated_late";
        return 0;
    }
    if (!hash_ok(X4P(VCAM_ANIMATED_FN), VCAM_ANIMATED_SIZE, VCAM_ANIMATED_SHA)) {
        vcam_why = "animated_pins";
        return 0;
    }
    vcam_animated_notes = 0;
    vcam_animated = 1;
    return 1;
}
/* The session's end: no stand-in stays in the shadow's list. */
static void vcam_stop(void) {
    if (!vcam_armed) {
        return;
    }
    if (view_page) {
        memset(view_page + VIEW_PAGE_SHADOW + 0x2c0, 0, 0x108);
    }
    vcam_shown = 0;
    vcam_armed = 0;
    vcam_animated = 0;
    memset(vcams, 0, sizeof(vcams));
}

/* ---- Status row ---- */

/* ids= the shown anchors' IDs; animated= on/notes; at= first latches anchored at the camera/at the target. */
static int vcam_status(char *out, size_t capacity) {
    unsigned noted = 0;
    char ids[VCAM_MAX * 18 + 2] = "-";
    int k = 0;
    for (unsigned i = 0; i < VCAM_MAX; i++) {
        noted += vcams[i].used != 0;
    }
    for (unsigned i = 0; i < vcam_shown; i++) {
        k += snprintf(ids + k, sizeof(ids) - (size_t)k, "%s%llx", i ? "," : "",
                      (unsigned long long)vcam_shown_ids[i]);
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", vcam_armed);
    status_uint(&row, "shown", vcam_shown);
    status_text(&row, "ids", ids);
    status_uint(&row, "noted", noted);
    status_u64(&row, "adds", vcam_adds);
    status_u64(&row, "ends", vcam_ends);
    status_u64(&row, "dropped", vcam_dropped);
    status_u64(&row, "gone", vcam_gone);
    status_u64(&row, "local", vcam_local);
    status_u64(&row, "other", vcam_other);
    status_u64(&row, "no_shot", vcam_no_shot);
    status_u64(&row, "full", vcam_full);
    status_u64(&row, "chains", vcam_chains);
    status_u64(&row, "peak", vcam_peak);
    status_key(&row, "animated");
    status_append_int(&row, vcam_animated);
    status_append_text(&row, "/");
    status_append_u64(&row, vcam_animated_notes);
    status_text(&row, "why", vcam_why);
    status_key(&row, "at");
    status_append_u64(&row, vcam_at_camera);
    status_append_text(&row, "/");
    status_append_u64(&row, vcam_at_target);
    return status_end(&row);
}
