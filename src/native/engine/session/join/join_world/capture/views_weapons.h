/* Join world part: VIEWK, and version 13's small sections of weapons and views: SHOOT, ATTK, LIVEF, SPEC,
 * NAVC. Included by session/join/join_world.h only. */

/* ---- VIEWK, VIEWKC: the views the session left unpublished ---- */

#define JOIN_VIEW_FLAGS 0x3cu
#define JOIN_VIEW_ATTENTION 0x38u /* the view's published attention (u32) */
#define JOIN_VIEWF_STATION_VT 0x2b764d8u /* U::Station */
#define JOIN_VIEWF_ZONE_VT 0x2b66080u /* U::Zone */
#define JOIN_VIEW_CHILDREN 0x10u
/* join_viewk_cand: session/join/join_world/types.h */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static int join_viewk_cand_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_viewk_cand *)a)->portable, y = ((const join_viewk_cand *)b)->portable;
    return x < y ? -1 : x > y;
}
/* Every component with a pending view flag: both views, relative to the current one, and their children. */
static void join_capture_viewk(join_tables *t) {
    const uint32_t cur = join_view_index();
    uint32_t kcap = 0, ccap = 0, ncand = 0, candcap = 0;
    join_viewk_cand *cand = NULL;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *object = join_object(t->ids[i].runtime);
        uint32_t f0 = 0, f1 = 0;
        if (!object || !join_read(object + JOIN_VIEW_SLOTS + JOIN_VIEW_FLAGS, &f0, 4) ||
            !join_read(object + JOIN_VIEW_SLOTS + 0x80u + JOIN_VIEW_FLAGS, &f1, 4) ||
            !((f0 | f1) & JOIN_VIEWK_PENDING)) {
            continue;
        }
        join_viewk_cand c = {t->ids[i].portable, object};
        if (ncand >= JOIN_VIEWK_MAX / 2u || !JOIN_PUSH(cand, ncand, candcap, c)) {
            break;
        }
    }
    if (ncand > 1) {
        qsort(cand, ncand, sizeof(*cand), join_viewk_cand_cmp);
    }
    for (uint32_t i = 0; i < ncand; i++) {
        for (uint32_t rel = 0; rel < 2u; rel++) {
            const unsigned char *block = cand[i].object + JOIN_VIEW_SLOTS + (size_t)(cur ^ rel) * 0x80u;
            uintptr_t begin = 0;
            uint64_t n = 0;
            join_viewk_rec r;
            memset(&r, 0, sizeof(r));
            r.portable = cand[i].portable;
            r.rel = rel;
            (void)join_read(block + JOIN_VIEW_FLAGS, &r.vflags, 4);
            if (!join_grav_vector(block + JOIN_VIEW_CHILDREN, &begin, &n) || n > JOIN_VIEWK_CHILDREN ||
                (n && !join_read((void *)begin, join_grav_ids, (size_t)n * 8u))) {
                r.flags = JOIN_VIEWK_UNREAD;
                n = 0;
            }
            r.count = (uint32_t)n;
            for (uint64_t k = 0; k < n; k++) {
                join_viewkc_rec c;
                memset(&c, 0, sizeof(c));
                uint64_t runtime = 0;
                unsigned klass;
                c.portable = r.portable;
                c.rel = rel;
                c.index = (uint32_t)k;
                if (join_grav_ids[k] && join_read((void *)(uintptr_t)(join_grav_ids[k] + 8u), &runtime, 8) &&
                    runtime) {
                    c.child = join_key(runtime, &klass);
                }
                if (!c.child) {
                    r.flags |= JOIN_VIEWK_UNMAPPED;
                }
                if (!JOIN_PUSH(t->viewkc, t->nviewkc, ccap, c)) {
                    free(cand);
                    return;
                }
            }
            if (!JOIN_PUSH(t->viewk, t->nviewk, kcap, r)) {
                free(cand);
                return;
            }
        }
    }
    free(cand);
}
static int join_viewf_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_viewf_rec *)a)->portable, y = ((const join_viewf_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- SHOOT: the weapons' shoot controllers and last shot times ---- */

/* The weapon classes and the shoot controller classes, by primary vtable RVA. */
static const uint32_t join_shoot_weapon_vt[] = {0x2b68278u, 0x2b6e910u, 0x2b00620u, 0x2b02988u, 0x2b5fce8u};
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static const uint32_t join_shoot_ctl_vt[] = {0x2b7fcc0u, 0x2b7d088u, 0x2b7cf68u, 0x2b7cdf8u, 0x2b7d1a8u};
#endif /* X4MP_RUST_JOIN_WORLD */
#define JOIN_SHOOT_LASTSHOT 0x310u
#define JOIN_SHOOT_WFLAGS 0x30cu
#define JOIN_SHOOT_CTL 0x318u
static const uint32_t join_shoot_ctl_off[5] = {0x28u, 0x40u, 0x48u, 0x50u, 0x58u};
#define JOIN_SHOOT_AIM 0x60u
#define JOIN_SHOOT_TOL 0x80u /* the controller's aim cone (float) */
#define JOIN_SHOOT_CFLAGS 0x84u
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static uint32_t join_shoot_rva(const unsigned char *p, const uint32_t *set, unsigned n) {
    uintptr_t vt = 0;
    if (!p || !join_read(p, &vt, 8) || vt < (uintptr_t)image || X4R(vt) >= JOIN_FLIGHT_IMAGE) {
        return 0;
    }
    for (unsigned k = 0; k < n; k++) {
        if (X4R(vt) == set[k]) {
            return set[k];
        }
    }
    return 0;
}
/* A weapon's shot state into r, the portable ID left to the caller; 0 when it is none of the classes.
 * *ctlp: its controller when that is one of the classes (has_ctl), else NULL and only the last shot time. */
static int join_shoot_read(unsigned char *weapon, join_shoot_rec *r, unsigned char **ctlp) {
    unsigned char *ctl = NULL;
    join_shoot_rec c;
    memset(r, 0, sizeof(*r));
    *ctlp = NULL;
    if (!join_shoot_rva(weapon, join_shoot_weapon_vt, 5u) ||
        !join_read(weapon + JOIN_SHOOT_LASTSHOT, &r->lastshot, 8)) {
        return 0;
    }
    c = *r;
    if (!join_read(weapon + JOIN_SHOOT_CTL, &ctl, 8) || !ctl ||
        !(c.ctl_vt = join_shoot_rva(ctl, join_shoot_ctl_vt, 5u)) ||
        !join_read(weapon + JOIN_SHOOT_WFLAGS, c.wflags, 3) ||
        !join_read(ctl + JOIN_SHOOT_AIM, c.aim, sizeof(c.aim)) ||
        !join_read(ctl + JOIN_SHOOT_CFLAGS, c.cflags, 2) || !join_read(ctl + JOIN_SHOOT_TOL, &c.tol, 4)) {
        return 1;
    }
    for (unsigned k = 0; k < 5u; k++) {
        if (!join_read(ctl + join_shoot_ctl_off[k], &c.ctl[k], 8)) {
            return 1;
        }
    }
    for (unsigned k = 0; k < 3u; k++) {
        c.wflags[k] = c.wflags[k] != 0;
    }
    /* The controller's flags are a bit set, not a bool: written back as read. */
    c.has_ctl = 1;
    *r = c;
    *ctlp = ctl;
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
/* The save keeps a time to four decimals: a loaded value this close to the session's exact one is the same
 * time. */
#define JOIN_SAVE_ROUNDING 0.00006
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static int join_save_rounded(uint64_t mine, uint64_t want) {
    double a, b;
    memcpy(&a, &mine, 8);
    memcpy(&b, &want, 8);
    const double d = a - b;
    return d <= JOIN_SAVE_ROUNDING && d >= -JOIN_SAVE_ROUNDING;
}
/* A time the save writes exactly: its four decimals read back are the value itself. */
static int join_save_exact(uint64_t bits) {
    double v;
    char text[64];
    memcpy(&v, &bits, 8);
    if (snprintf(text, sizeof(text), "%.4f", v) <= 0) {
        return 0;
    }
    return strtod(text, NULL) == v;
}
#endif /* X4MP_RUST_JOIN_WORLD */
/* native_gate_join_shoot_far: a weapon whose last shot time at the admission is not the save's rounding of
 * the session's gets the session's time too. The weapon load resets an engaging gun's time from the load's
 * clock, and the gun then held fire on the joiner. Kinds: 0 equal, 1 the save's rounding (always written), 2
 * far. */
static int join_shoot_far_on;
static uint64_t join_shoot_far_written;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static int join_shoot_time_kind(uint64_t own, uint64_t want) {
    return own == want ? 0 : join_save_rounded(own, want) ? 1 : 2;
}
#endif /* X4MP_RUST_JOIN_WORLD */
/* Diagnostic: SHOOT's records whose controller the joiner lacked at the admission; counted again after T+1
 * and after T+2. */
static struct {
    uint64_t runtime;
    uint32_t ctl_vt;
} *join_shoot_late;
static uint32_t join_shoot_nlate, join_shoot_latecap;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static void join_shoot_late_probe(unsigned at) {
    if (at > 1u) {
        return;
    }
    for (uint32_t i = 0; i < join_shoot_nlate; i++) {
        unsigned char *weapon = join_object(join_shoot_late[i].runtime), *ctl = NULL;
        join_shoot_rec own;
        if (weapon && join_shoot_read(weapon, &own, &ctl) && ctl && own.ctl_vt == join_shoot_late[i].ctl_vt) {
            ++join_rx.shoot_late[at];
        }
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- ATTK: the destructibles' attack times ---- */

/* U::Destructible and the 77 classes deriving from it, by primary vtable RVA, sorted. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static const uint32_t join_attk_vt[] = {
        0x2a8ce88u, 0x2a8f1f0u, 0x2a932b8u, 0x2a95528u, 0x2a97908u, 0x2a99cd0u, 0x2a9bff0u, 0x2a9e2f8u,
        0x2aa4558u, 0x2aa69e8u, 0x2aa89d8u, 0x2aaca18u, 0x2aaefb8u, 0x2ab1130u, 0x2ab3148u, 0x2ab5378u,
        0x2ab7438u, 0x2acca90u, 0x2acec88u, 0x2ad0ff8u, 0x2ad58f8u, 0x2ad7a88u, 0x2adbdc0u, 0x2adde00u,
        0x2adfec8u, 0x2ae1fc0u, 0x2ae50d0u, 0x2af5ce0u, 0x2af7fa8u, 0x2af9e88u, 0x2afc1f8u, 0x2afe0b8u,
        0x2b00620u, 0x2b02988u, 0x2b04ba8u, 0x2b06fb0u, 0x2b0d238u, 0x2b0f198u, 0x2b11168u, 0x2b13b50u,
        0x2b19760u, 0x2b1b848u, 0x2b22880u, 0x2b24b80u, 0x2b288b0u, 0x2b2cae8u, 0x2b2e9c0u, 0x2b36658u,
        0x2b3cf48u, 0x2b3f228u, 0x2b41108u, 0x2b43330u, 0x2b4f8a0u, 0x2b518c8u, 0x2b53918u, 0x2b55968u,
        0x2b57900u, 0x2b59950u, 0x2b5bb40u, 0x2b5dab8u, 0x2b5fce8u, 0x2b63c18u, 0x2b68278u, 0x2b6a740u,
        0x2b6e910u, 0x2b74548u, 0x2b764d8u, 0x2b789b0u, 0x2b7d738u, 0x2b7feb8u, 0x2b82440u, 0x2b84a98u,
        0x2b99a88u, 0x2b9bff8u, 0x2ba3240u, 0x2c2ff40u, 0x2c34050u, 0x2c36278u};
#endif /* X4MP_RUST_JOIN_WORLD */
#define JOIN_ATTK_ATTACKER 0x298u
#define JOIN_ATTK_METHOD 0x2a8u
#define JOIN_ATTK_TIMES 0x2b0u /* attacktime, shipattacktime, intentionalattacktime */
/* A destructible's attack times and attacker; 0 when it is none of the classes. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static int join_attk_read(unsigned char *object, join_attk_rec *r) {
    uintptr_t vt = 0;
    uint64_t attacker = 0;
    memset(r, 0, sizeof(*r));
    if (!object || !join_read(object, &vt, 8) || vt < (uintptr_t)image || X4R(vt) >= JOIN_FLIGHT_IMAGE) {
        return 0;
    }
    const uint32_t rva = (uint32_t)(X4R(vt));
    uint32_t lo = 0, hi = (uint32_t)(sizeof(join_attk_vt) / sizeof(join_attk_vt[0]));
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (join_attk_vt[mid] == rva) {
            break;
        }
        if (join_attk_vt[mid] < rva) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo >= hi) {
        return 0;
    }
    if (!join_read(object + JOIN_ATTK_TIMES, r->times, sizeof(r->times)) ||
        !join_read(object + JOIN_ATTK_ATTACKER, &attacker, 8) ||
        !join_read(object + JOIN_ATTK_METHOD, &r->method, 4)) {
        return 0;
    }
    unsigned klass;
    r->attacker = attacker ? join_key(attacker, &klass) : 0;
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- LIVEF: the live publication bit ---- */

/* The classes whose slot 646 is U::Positional's own, by primary vtable RVA, sorted. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static const uint32_t join_livef_vt[] = {
        0x2a8adf8u, 0x2a8ce88u, 0x2a8f1f0u, 0x2a932b8u, 0x2a95528u, 0x2a97908u, 0x2a99cd0u, 0x2a9bff0u,
        0x2a9e2f8u, 0x2aa0628u, 0x2aa2498u, 0x2aa4558u, 0x2aa69e8u, 0x2aa89d8u, 0x2aaca18u, 0x2aaefb8u,
        0x2ab1130u, 0x2ab3148u, 0x2ab5378u, 0x2ab7438u, 0x2abf5e8u, 0x2acca90u, 0x2acec88u, 0x2ad0ff8u,
        0x2ad3458u, 0x2ad58f8u, 0x2ad7a88u, 0x2ad9ca0u, 0x2adbdc0u, 0x2adde00u, 0x2adfec8u, 0x2ae1fc0u,
        0x2ae50d0u, 0x2ae7450u, 0x2af5ce0u, 0x2af7fa8u, 0x2af9e88u, 0x2afc1f8u, 0x2afe0b8u, 0x2b00620u,
        0x2b02988u, 0x2b04ba8u, 0x2b06fb0u, 0x2b091e0u, 0x2b0b398u, 0x2b0d238u, 0x2b0f198u, 0x2b11168u,
        0x2b13b50u, 0x2b15e38u, 0x2b19760u, 0x2b1b848u, 0x2b1ea48u, 0x2b20990u, 0x2b22880u, 0x2b24b80u,
        0x2b26a78u, 0x2b288b0u, 0x2b2ad60u, 0x2b2cae8u, 0x2b2e9c0u, 0x2b30a08u, 0x2b329a8u, 0x2b36658u,
        0x2b38a48u, 0x2b3ac58u, 0x2b3cf48u, 0x2b3f228u, 0x2b41108u, 0x2b43330u, 0x2b462c8u, 0x2b4f8a0u,
        0x2b518c8u, 0x2b53918u, 0x2b55968u, 0x2b57900u, 0x2b59950u, 0x2b5bb40u, 0x2b5dab8u, 0x2b5fce8u,
        0x2b61f30u, 0x2b63c18u, 0x2b66080u, 0x2b68278u, 0x2b6a740u, 0x2b6cc38u, 0x2b6e910u, 0x2b70ba0u,
        0x2b74548u, 0x2b764d8u, 0x2b789b0u, 0x2b7afe8u, 0x2b7d738u, 0x2b7feb8u, 0x2b82440u, 0x2b84a98u,
        0x2b902a0u, 0x2b91fe0u, 0x2b93d20u, 0x2b99a88u, 0x2b9bff8u, 0x2ba3240u, 0x2c21248u, 0x2c23018u,
        0x2c24dd8u, 0x2c26b88u, 0x2c2a1a8u, 0x2c2cee0u, 0x2c2ff40u, 0x2c321d8u, 0x2c34050u, 0x2c36278u,
        0x2c39778u, 0x2c3c598u, 0x2c40d18u, 0x2c42ac8u};
#endif /* X4MP_RUST_JOIN_WORLD */
#define JOIN_LIVEF_FLAGS 0x1e4u
/* The live bit as the object's setup would compute it now (slot 646 replicated by reads) into *fresh, its
 * live flags into *live; 0 when it is none of the classes or unreadable. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static int join_livef_read(unsigned char *object, uint32_t *fresh, uint32_t *live) {
    uintptr_t vt = 0;
    unsigned char *macro = NULL, *inner = NULL;
    uint64_t m1c0 = 0, p208 = 0;
    int32_t i68 = 0;
    if (!object || !join_read(object, &vt, 8) || vt < (uintptr_t)image || X4R(vt) >= JOIN_FLIGHT_IMAGE) {
        return 0;
    }
    const uint32_t rva = (uint32_t)(X4R(vt));
    uint32_t lo = 0, hi = (uint32_t)(sizeof(join_livef_vt) / sizeof(join_livef_vt[0]));
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (join_livef_vt[mid] == rva) {
            break;
        }
        if (join_livef_vt[mid] < rva) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo >= hi || !join_read(object + JOIN_LIVEF_FLAGS, live, 4) || !join_read(object + 0x68, &i68, 4) ||
        !join_read(object + 0x208, &p208, 8) || !join_read(object + 0x60, &macro, 8)) {
        return 0;
    }
    if (!i68 && macro && join_read(macro + 0x48, &inner, 8) && inner) {
        (void)join_read(inner + 0x1c0, &m1c0, 8);
    }
    *fresh = !i68 && m1c0 && p208 ? 0u : JOIN_LIVEF_BITS;
    return 1;
}
static int join_livef_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_livef_rec *)a)->portable, y = ((const join_livef_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static void join_capture_livef(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        uint32_t fresh = 0, live = 0;
        if (!t->ids[i].portable || !join_livef_read(join_object(t->ids[i].runtime), &fresh, &live) ||
            (live & JOIN_LIVEF_BITS) == fresh) {
            continue;
        }
        join_livef_rec r = {t->ids[i].portable, live & JOIN_LIVEF_BITS, ~live & JOIN_LIVEF_BITS};
        if (!JOIN_PUSH(t->livef, t->nlivef, cap, r)) {
            return;
        }
    }
    if (t->nlivef > 1) {
        qsort(t->livef, t->nlivef, sizeof(*t->livef), join_livef_cmp);
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- SPEC: the view cache specification entries ---- */

#define JOIN_SPEC_LIST 0xd8u
#define JOIN_SPEC_MAX 32u
/* join_spec_entry: session/join/join_world/types.h */
/* A component's specification entries, at most JOIN_SPEC_MAX, their address into *at; the count, -1 when
 * unreadable. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static int join_spec_read(unsigned char *object, join_spec_entry *out, unsigned char **at) {
    unsigned char *list = NULL, *entries;
    uint64_t cap = 0, count = 0;
    if (!object || !join_read(object + JOIN_SPEC_LIST, &list, 8)) {
        return -1;
    }
    if (!list) {
        return 0;
    }
    if (!join_read(list + 0x80, &cap, 8) || !join_read(list + 0x88, &count, 8) || count > cap ||
        count > JOIN_SPEC_MAX) {
        return -1;
    }
    entries = list;
    if (cap != 4u && !join_read(list, &entries, 8)) {
        return -1;
    }
    if (count && (!entries || !join_read(entries, out, (size_t)count * sizeof(*out)))) {
        return -1;
    }
    *at = entries;
    return (int)count;
}
#endif /* X4MP_RUST_JOIN_WORLD */
/* An entry the joiner lacks is added through X4's AddCacheSpecification, which keeps the counts up the parent
 * chain. Only entries without an interval are carried, since the engine draws a phase for those, and not the
 * one-shot kind 7. */
#define JOIN_SPEC_ADD 0x3d5180u
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: native_calls.rs */
static void join_spec_add_native(unsigned char *object, const join_spec_rec *r) {
#ifdef JW_PLANT_R10_SPEC
    const uint32_t flags = r->kind;
#else
    const uint32_t flags = r->flags;
#endif
    ((void (*)(void *, int, const uint32_t *, int, double))(void *)(X4P(JOIN_SPEC_ADD)))(
            object, (int)r->kind, &flags, (int)r->klass, 0.0);
}
#endif
typedef void (*join_spec_add_fn)(unsigned char *, const join_spec_rec *);
static join_spec_add_fn join_spec_add = join_spec_add_native; /* tests replace it */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: native_calls.rs */
/* An engine component (its vtable in the image): the add calls engine code on it. */
static int join_spec_engine(const unsigned char *object) {
#ifndef JOIN_OWN_PLATFORM
    uintptr_t vt = 0;
    return object && join_read(object, &vt, 8) && vt >= (uintptr_t)image && X4R(vt) < JOIN_FLIGHT_IMAGE;
#else
    (void)object;
    return 0; /* the Linux gate: its own entry (not yet) */
#endif
}
/* In Rust: views_weapons.rs */
static int join_spec_cmp(const void *a, const void *b) {
    const join_spec_rec *x = a, *y = b;
    return x->portable < y->portable   ? -1
           : x->portable > y->portable ? 1
           : x->kind < y->kind         ? -1
                                       : x->kind > y->kind;
}
static void join_capture_spec(join_tables *t) {
    uint32_t cap = 0;
    join_spec_entry e[JOIN_SPEC_MAX];
    unsigned char *at = NULL;
    for (uint32_t i = 0; i < t->nids; i++) {
        const int n = t->ids[i].portable ? join_spec_read(join_object(t->ids[i].runtime), e, &at) : 0;
        for (int k = 0; k < n; k++) {
            int dup = 0;
            for (int m = 0; m < k; m++) {
                dup |= e[m].kind == e[k].kind;
            }
            if (dup) {
                continue; /* one per kind (AddCacheSpecification merges): the first */
            }
            join_spec_rec r = {t->ids[i].portable, e[k].kind,     e[k].flags, e[k].klass,
                               e[k].trunc,         e[k].interval, e[k].last};
            if (!JOIN_PUSH(t->spec, t->nspec, cap, r)) {
                return;
            }
        }
    }
    if (t->nspec > 1) {
        qsort(t->spec, t->nspec, sizeof(*t->spec), join_spec_cmp);
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- JOBS and JOBG: captured and admitted in session/join/join.h ---- */

static void join_capture_jobs(join_tables *t); /* by the job DB's layout */
static void join_admit_jobs(const join_tables *s);
static void join_capture_jobg(join_tables *t);
static void join_admit_jobg(const join_tables *s);

/* ---- NAVC: the navigation controllers' cached transform and velocity ---- */

#define JOIN_NAVC_CACHE 0x60u
/* An object's navigation controller; NULL when it has none. */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static unsigned char *join_navc_controller(unsigned char *object) {
    unsigned char *c = NULL;
    uintptr_t vt = 0;
    return object && join_read(object + JOIN_CONTROLLER, &c, 8) && c && join_read(c, &vt, 8) &&
                           vt == (uintptr_t)X4P(JOIN_NAV_VTABLE)
                   ? c
                   : NULL;
}
static int join_navc_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_navc_rec *)a)->portable, y = ((const join_navc_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static void join_capture_navc(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *c = t->ids[i].portable ? join_navc_controller(join_object(t->ids[i].runtime)) : NULL;
        join_navc_rec r;
        if (!c || !join_read(c + JOIN_NAVC_CACHE, r.cache, sizeof(r.cache))) {
            continue;
        }
        r.portable = t->ids[i].portable;
        if (!JOIN_PUSH(t->navc, t->nnavc, cap, r)) {
            return;
        }
    }
    if (t->nnavc > 1) {
        qsort(t->navc, t->nnavc, sizeof(*t->navc), join_navc_cmp);
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */

/* ---- The ATTK and SHOOT captures: only times the save cannot hold ---- */

#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/views_weapons.rs */
static int join_attk_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_attk_rec *)a)->portable, y = ((const join_attk_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static void join_capture_attk(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        join_attk_rec r;
        if (!t->ids[i].portable || !join_attk_read(join_object(t->ids[i].runtime), &r) ||
            (join_save_exact(r.times[0]) && join_save_exact(r.times[1]) && join_save_exact(r.times[2]))) {
            continue;
        }
        r.portable = t->ids[i].portable;
        if (!JOIN_PUSH(t->attk, t->nattk, cap, r)) {
            return;
        }
    }
    if (t->nattk > 1) {
        qsort(t->attk, t->nattk, sizeof(*t->attk), join_attk_cmp);
    }
}
static int join_shoot_cmp(const void *a, const void *b) {
    uint64_t x = ((const join_shoot_rec *)a)->portable, y = ((const join_shoot_rec *)b)->portable;
    return x < y ? -1 : x > y;
}
static void join_capture_shoot(join_tables *t) {
    uint32_t cap = 0;
    for (uint32_t i = 0; i < t->nids; i++) {
        unsigned char *weapon = t->ids[i].portable ? join_object(t->ids[i].runtime) : NULL, *ctl = NULL;
        join_shoot_rec r;
        if (!weapon || !join_shoot_read(weapon, &r, &ctl) || (!r.has_ctl && join_save_exact(r.lastshot))) {
            continue;
        }
        r.portable = t->ids[i].portable;
        if (!JOIN_PUSH(t->shoot, t->nshoot, cap, r)) {
            return;
        }
    }
    if (t->nshoot > 1) {
        qsort(t->shoot, t->nshoot, sizeof(*t->shoot), join_shoot_cmp);
    }
}
#endif /* X4MP_RUST_JOIN_WORLD */
