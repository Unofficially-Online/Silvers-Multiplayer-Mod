/* Camera samples and guarded X4 lookups for a guest's local pilot chair. */
#define UICS_PLAYER_FACTION 0x38f4bd0u   /* g_PlayerFaction (a pointer) */
#define UICS_PICK_REACH 4.0f
#define UICS_SEAT_NODE 0x74c2d0u       /* GetNodeTransform, the picked interactable's pose at the click */
#define UICS_SEAT_NODE_SIZE 0x242u
#define UICS_SEAT_NODE_SHA "0f7247795dc7a948cbc5595117b28914ea8ef3a33e090b93fddd55017f6ff6ed"
typedef float *(*uics_seat_node_fn)(void *, float *, void *, double, unsigned char, unsigned char, void *);
static uics_seat_node_fn uics_seat_node;
static char uics_seat_why_text[160] = "-";
static int uics_seat_pick_on = 1; /* enabled with the guest chair checks */
/* 8c2c00's walk from a picked element to the interactable one; NULL none (its record's control position into *position). */
static unsigned char *uics_pick_interactable(unsigned char *element, int *position) {
    for (unsigned depth = 0; element && depth < 16; depth++) {
        unsigned char *record = NULL;
        uint64_t has = 0;
        uint32_t flags = 0;
        if (!read_local(element + 0x170, &record, 8) || !record) {
            return NULL;
        }
        if (read_local(record + 0x128, &has, 8) && has && read_local(record + 0xf0, &flags, 4) &&
            (flags >> 27 & 1u)) {
            return read_local(record + 0x120, position, 4) ? element : NULL;
        }
        if (!read_local(record + 0x40, &element, 8)) {
            return NULL;
        }
    }
    return NULL;
}
#ifndef X4MP_RUST_UI_COMPSLOT
/* ControlPositionAction::possible (35b5c9..35b88d). The camera hit can read zero from across the cockpit.
 * Measure from the walker to the closest point of the chair's box in the part's own frame. */
static float uics_seat_gap2(const float walker[16], const float chair[16], const float box[8]) {
    const float x = walker[0] - chair[0], y = walker[1] - chair[1], z = walker[2] - chair[2];
    float d[3];
    for (unsigned i = 0; i < 3; i++) {
        const float *axis = chair + 4 * (i + 1);
        const float offset = x * axis[0] + y * axis[1] + z * axis[2] - box[4 + i];
        const float len2 = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
        if (!isfinite(offset) || !isfinite(len2) || len2 < 0.99f || len2 > 1.01f || !isfinite(box[i]) ||
            box[i] < 0.0f) {
            return -1;
        }
        const float outside = fabsf(offset) - box[i];
        d[i] = outside > 0 ? outside : 0;
    }
    return d[0] * d[0] + (d[1] * d[1] + d[2] * d[2]);
}
#endif
static float (*uics_seat_distance_test)(unsigned k, unsigned char *component, unsigned char *part);
static float uics_seat_distance2(unsigned k, unsigned char *component, unsigned char *part) {
    if (uics_seat_distance_test) {
        return uics_seat_distance_test(k, component, part);
    }
    unsigned char *bounds = NULL, *model = NULL;
    float box[8];
    double now = 0;
    if (!uics_seat_node || !pftr_relative || !pnat_fn.time || k < 2 || k > PILOT_SLOTS || !pslots[k].player ||
        !read_local(part + 0x20, &bounds, 8)) {
        return -1;
    }
    if (!bounds) {
        if (!read_local(part + 0x10, &model, 8) || !model) {
            return -1;
        }
        bounds = model + 0x40;
    }
    if (!read_local(bounds, box, sizeof(box)) || !pnat_fn.time(&now) || !isfinite(now)) {
        return -1;
    }
    __attribute__((aligned(16))) float walker[16], chair[16];
    pftr_identity(walker);
    float gap = -1;
    __try {
        pftr_relative(pslots[k].player, walker, now, component, 0);
        if (uics_seat_node(component, chair, part, now, 1, 1, NULL) == chair) {
            gap = uics_seat_gap2(walker, chair, box);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        gap = -1;
    }
    return gap;
}
static void *(*uics_owner_test)(void *object); /* tests: in place of X4's true owner */
static void *uitrade_owner(void *object); /* ui_trade/factions.h, included later */
static void *uics_owner_of(void *object) {
    void *owner = NULL;
    int fault = 0;
    if (!object) {
        return NULL;
    }
    if (uics_owner_test) {
        return uics_owner_test(object);
    }
    __try {
        owner = uitrade_owner(object);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    return fault ? NULL : owner;
}
static unsigned char *(*uics_occupant_test)(unsigned char *component,
                                            unsigned char *ship); /* tests: in place of X4's lookups */
static int uics_room_class(void *component) {
    void **vtable = NULL;
    if (!component || !read_local(component, &vtable, 8) || !vtable) {
        return 0;
    }
    return ((unsigned char (*)(void *, int))vtable[0x11e8u / 8u])(component, PHELM_ROOM_CLASS) != 0;
}
/* An unavailable lookup does not establish that a seat is empty. */
static int uics_pilot_occupant(unsigned char *component, unsigned char *ship, unsigned char **occupant) {
    void *out = NULL;
    int fault = 0;
    if (uics_occupant_test) {
        *occupant = uics_occupant_test(component, ship);
        return 1;
    }
    if (!phelm_fn.occupant || !phelm_fn.room_occupant) {
        return 0;
    }
    __try {
        if (component == ship) {
            phelm_fn.occupant(ship, &out, PHELM_PILOT_TYPE);
        } else if (uics_room_class(component)) {
            phelm_fn.room_occupant(component, &out, PHELM_PILOT_TYPE);
        } else {
            fault = 1;
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        return 0;
    }
    *occupant = (unsigned char *)out;
    return 1;
}
/* Shared text formatting preserves C's diagnostic rounding in both implementations. */
static void uics_chair_format(char *text, size_t capacity, const char *why, float hit, uint64_t pick_id,
                              int position, int pilot, uint64_t occupant_id, int owned, const char *sit,
                              float gap) {
    if (text) {
        snprintf(text, capacity, "%llu/%s/hit%.1f/pick%llx/pos%d.%d/occ%llx.%d/sit%s/gap2=%.2f",
                 (unsigned long long)stats.issued, why ? why : "ok", (double)hit, (unsigned long long)pick_id,
                 position, pilot, (unsigned long long)occupant_id, owned, sit, (double)gap);
    }
}
#ifndef X4MP_RUST_UI_COMPSLOT
/* The terms, read for this client's walking slot k from the player the click's pick ran on (header above): NULL all pass,
 * else the first failing one; *sit the sit term when they pass. */
static const char *uics_seat_why(unsigned k, unsigned char *player, const char **sit, char *text,
                                 size_t capacity, int *picked) {
    float hit = -1.0f;
    unsigned char *component = NULL, *element = NULL, *here = pfslot_ship_at(k, 1), *occupant = NULL;
    int position = 0, pilot = 0, owned = 0;
    uint64_t pick_id = 0, occupant_id = 0, target = 0;
    void *faction = NULL;
    const char *why = NULL;
    *sit = "-";
    *picked = 0;
    if (!here) {
        why = "no_ship";
    } else if (!player || !read_local(player + 0x6c80, &hit, 4) ||
               !read_local(player + 0x6c88, &component, 8) || !read_local(player + 0x6c90, &element, 8) ||
               !isfinite(hit) || hit < 0.0f || !component) {
        why = "no_pick";
    }
    if (component) {
        (void)read_local(component + 8, &pick_id, 8);
    }
    if (!why && here == pslots[k].ship && (!read_local(player + PRES_TARGET, &target, 8) || target)) {
        why = "target";
    }
    if (!why && (!uics_under(component, here) || pfslot_ship_of(component) != here)) {
        why = "pick_elsewhere";
    }
    unsigned char *const part = why ? NULL : uics_pick_interactable(element, &position);
    if (!why && !part) {
        why = "interactable";
    }
    if (pnat_base) {
        (void)read_local(X4B(pnat_base, PSLOT_PILOT_POSITION), &pilot, 4);
    }
    if (!why && (pilot <= 0 || pilot >= 0xffffff || position != pilot)) {
        why = "position";
    }
    if (!why && (!pnat_base || !read_local(X4B(pnat_base, UICS_PLAYER_FACTION), &faction, 8) || !faction ||
                 uics_owner_of(here) != faction)) {
        why = "owner";
    }
    if (!why && !uics_pilot_occupant(component, here, &occupant)) {
        why = "occupant_unknown";
    }
    if (!why) {
        if (occupant) {
            (void)read_local(occupant + 8, &occupant_id, 8);
            owned = uics_owner_of(occupant) == faction;
        }
        if (occupant && !owned) {
            why = "occupant";
        }
    }
    const float gap = why ? -1 : uics_seat_distance2(k, component, part);
    if (!why && (!isfinite(gap) || gap < 0)) {
        why = "reach_unknown";
    }
    if (!why && gap > UICS_PICK_REACH * UICS_PICK_REACH) {
        why = "reach";
    }
    if (!why) {
        *sit = uics_seat_term_at(k, UICS_CLASS_CONTROL, component, pilot);
        if (!*sit) {
            *sit = "ok";
            if (here == pslots[k].ship) {
                *picked = pilot;
            }
        }
    }
    uics_chair_format(text, capacity, why, hit, pick_id, position, pilot, occupant_id, owned, *sit, gap);
    return why;
}

#endif
static void uics_chair_arm(int pinned) {
    snprintf(uics_seat_why_text, sizeof(uics_seat_why_text), "-");
    uics_seat_node =
            pinned && hash_ok(X4B(pnat_base, UICS_SEAT_NODE), UICS_SEAT_NODE_SIZE, UICS_SEAT_NODE_SHA)
                    ? (uics_seat_node_fn)(void *)X4B(pnat_base, UICS_SEAT_NODE)
                    : NULL;
}
static int uics_chair_probe(unsigned k, unsigned char *player, char *text, size_t capacity) {
    const char *sit = "-";
    int picked = 0;
    if (uics_seat_why(k, player, &sit, text, capacity, &picked) || strcmp(sit, "ok")) {
        return -1;
    }
    return picked;
}
