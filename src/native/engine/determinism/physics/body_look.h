/* Body look: an object's physics bodies as X4 keeps them, one part per record (diagnostic, read only).
 * For each record (body 0, body 1, and a gate's or accelerator's trigger record) it names the scene,
 * the scene's anchor zone, the Jolt body's motion type and position, and where X4 would make that
 * body now. A body far from where it would be made sits in another frame than its scene's anchor.
 * Use it from Lua: gate.body_look(runtime ID) (tools: gatesnear --look). No switch; no digest.
 * Limits: calls X4's GetTransformRelativeTo only. History: docs/native/history/body_look.md */

/* Entry points.
 *   lua_body_look(L)   Lua gate.body_look(runtime ID), UI thread: the text, or nil without the object
 * A part's text: its tag (0, 1, t); the scene (A, B, C.. the view scenes', U the universe's, ? another);
 * the anchor zone (k portable key, r runtime ID) and same/other cluster; m the motion type; pos; want,
 * where a body made now would be; d the distance. "none" for a record that is not there; "want=none"
 * when X4's function is not the pinned one or the thread has no game time. */

/* ---- Locating a record's body ---- */

#define BLOOK_TRIGGER 0x410u /* U::TriggerObject: the trigger's physics record */
#define BLOOK_GTR X4_RVA_COMPONENT_TRANSFORM_RELATIVE_TO
#define BLOOK_TEXT 1024u
typedef void (*blook_gtr_fn)(void *component, float *inout, double time, void *space, unsigned char flag);
/* The record at object+offset and its Jolt body (session/join/join_body.h join_body_locate's checks). */
static int blook_locate(unsigned char *object, unsigned offset, unsigned char **record, unsigned char **scene,
                        unsigned char **body) {
    unsigned char *r, *xbody, *s, *system, *iface, *manager, *bodies, *b;
    unsigned char *owner, *userdata;
    uint32_t id, actual;
    uint64_t count;
    if (!join_read(object + offset, &r, 8) || !r) {
        return 0;
    }
    if (!join_read(r, &owner, 8) || owner != object || !join_read(r + 0x10, &xbody, 8) || !xbody ||
        !join_read(xbody + 8, &id, 4) || id == 0xffffffffu || !join_read(r + 0x18, &s, 8) || !s ||
        !join_read(s + 0x20, &system, 8) || !system || !join_read(system + 0x1b8, &iface, 8) || !iface ||
        !join_read(iface + 8, &manager, 8) || !manager || !join_read(manager, &count, 8) ||
        (id & 0x7fffffu) >= count || count > 0x800000u || !join_read(manager + 0x10, &bodies, 8) || !bodies ||
        !join_read(bodies + (id & 0x7fffffu) * 8u, &b, 8) || !b || ((uintptr_t)b & 1u) ||
        !join_read(b + 0x70, &actual, 4) || actual != id || !join_read(b + 0x50, &userdata, 8) ||
        userdata != r) {
        return 0;
    }
    *record = r;
    *scene = s;
    *body = b;
    return 1;
}

/* ---- Scene and game time ---- */

static char blook_scene_name(const void *scene) {
    static const struct {
        unsigned rva;
        char name;
    } known[3] = {{X4_RVA_PHYSICS_SCENE_MAIN, 'A'},
                  {X4_RVA_PHYSICS_SCENE_CUTSCENE, 'B'},
                  {X4_RVA_PHYSICS_SCENE_THIRD, 'U'}};
    void *p = NULL;
    for (unsigned i = 0; i < 3; i++) {
        if (read_local(X4P(known[i].rva), &p, 8) && p && p == scene) {
            return known[i].name;
        }
    }
    for (unsigned i = 0; i < VSC_EXTRA; i++) {
        if (vsc_extra[i] && vsc_extra[i] == scene) {
            return (char)('C' + i);
        }
    }
    return '?';
}
/* The calling thread's game time, as X4's own callers of GetTransformRelativeTo read it; 0 when X4
 * has not set the thread up. */
static int blook_now(double *now) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    unsigned char *block = tls ? (unsigned char *)tls[0] : NULL;
    return block && block[0x10] && read_local(block + 0x300, now, 8);
}

/* ---- The text ---- */

/* A part's wanted position (the object relative to the scene's anchor, at the thread's game time) and its
 * distance from where the body is; "none" without an anchor or time, "fault" when X4's call faults. */
static void blook_part_want(status_row *row, unsigned char *object, unsigned char *anchor,
                            const float pos[3]) {
    _Alignas(16) float posrot[16] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    double now = 0;
    if (!anchor || !blook_now(&now) || !hash_ok(X4P(BLOOK_GTR), 0x40, SBODY_GTR_SHA)) {
        status_text(row, "want", "none");
        return;
    }
    int ok = 1;
    __try {
        ((blook_gtr_fn)(void *)X4P(BLOOK_GTR))(object, posrot, now, anchor, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    if (!ok) {
        status_text(row, "want", "fault");
        return;
    }
    const float dx = pos[0] - posrot[0], dy = pos[1] - posrot[1], dz = pos[2] - posrot[2];
    status_key(row, "want");
    status_append_fixed(row, posrot[0], 1);
    status_append_text(row, ",");
    status_append_fixed(row, posrot[1], 1);
    status_append_text(row, ",");
    status_append_fixed(row, posrot[2], 1);
    status_fixed(row, "d", sqrtf(dx * dx + dy * dy + dz * dz), 1);
}
/* One record's part. The wanted position is the object relative to the scene's anchor, at the thread's
 * game time. */
static int blook_part(unsigned char *object, unsigned offset, const char *tag, char *out, size_t capacity) {
    unsigned char *record = NULL, *scene = NULL, *body = NULL, *anchor = NULL, motion = 0xff;
    float pos[3] = {0, 0, 0};
    if (!blook_locate(object, offset, &record, &scene, &body)) {
        status_row row = status_begin(out, capacity);
        status_separate(&row);
        status_append_text(&row, tag);
        status_append_text(&row, ":none");
        return status_length(&row);
    }
    if (!join_read(body, pos, 12) || !join_read(body + 0x78, &motion, 1)) {
        status_row row = status_begin(out, capacity);
        status_separate(&row);
        status_append_text(&row, tag);
        status_append_text(&row, ":unreadable");
        return status_length(&row);
    }
    char where[48] = "none";
    if (join_read(scene + 0x40, &anchor, 8) && anchor) {
        uint64_t runtime = 0;
        unsigned klass = WORLD_KEY_NONE;
        const uint64_t key =
                join_read(anchor + 8, &runtime, 8) && runtime ? world_identity_key(runtime, &klass) : 0;
        const void *cluster = rc_ancestor(object, 0xf);
        snprintf(where, sizeof(where), "%c%016llx/%s", key ? 'k' : 'r',
                 (unsigned long long)(key ? key : runtime),
                 cluster && rc_ancestor(anchor, 0xf) == cluster ? "same" : "other");
    }
    status_row row = status_begin(out, capacity);
    status_separate(&row);
    status_append_text(&row, tag);
    status_append_text(&row, ":");
    status_append_char(&row, blook_scene_name(scene));
    status_append_text(&row, "@");
    status_append_text(&row, where);
    status_uint(&row, "m", motion);
    status_key(&row, "pos");
    status_append_fixed(&row, pos[0], 1);
    status_append_text(&row, ",");
    status_append_fixed(&row, pos[1], 1);
    status_append_text(&row, ",");
    status_append_fixed(&row, pos[2], 1);
    if (!status_fits(&row)) {
        return status_length(&row);
    }
    blook_part_want(&row, object, anchor, pos);
    return status_length(&row);
}
/* The parts of one object: 0, 1 and, when its trigger record is one (its owner is the object), t. */
static int blook_text(unsigned char *object, char *out, size_t capacity) {
    static const struct {
        unsigned offset;
        const char *tag;
    } parts[3] = {{0x260u, "0"}, {0x268u, "1"}, {BLOOK_TRIGGER, "t"}};
    size_t used = 0;
    for (unsigned i = 0; i < 3; i++) {
        char one[300];
        const int n = blook_part(object, parts[i].offset, parts[i].tag, one, sizeof(one));
        if (n < 0 || (size_t)n >= sizeof(one)) {
            return 0;
        }
        if (i == 2 && !strcmp(one, "t:none")) {
            break;
        }
        const int m = snprintf(out + used, capacity - used, "%s%s", used ? " " : "", one);
        if (m < 0 || (size_t)m >= capacity - used) {
            return 0;
        }
        used += (size_t)m;
    }
    return 1;
}
static int lua_body_look(lua_State *L) {
    const double runtime = p_lua_tonumber(L, 1);
    char out[BLOOK_TEXT];
    if (!accept_ui() || !isfinite(runtime) || runtime < 1 || runtime > 2199023255551.0 ||
        floor(runtime) != runtime) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned char *object = join_object((uint64_t)runtime);
    if (!object || !blook_text(object, out, sizeof(out))) {
        p_lua_pushnil(L);
        return 1;
    }
    /* The attention level and which record words are set: a part "none" with its word set is a record
     * whose body the scene does not hold. */
    {
        uint32_t level = 0;
        void *words[3] = {NULL, NULL, NULL};
        const size_t used = strlen(out);
        x4_component_read_attention_at(object, &level, 4);
        read_local(object + 0x260, &words[0], 8);
        read_local(object + 0x268, &words[1], 8);
        read_local(object + BLOOK_TRIGGER, &words[2], 8);
        status_row row = status_continue(out + used, sizeof(out) - used);
        status_uint(&row, "att", level);
        status_key(&row, "rec");
        status_append_int(&row, words[0] != NULL);
        status_append_int(&row, words[1] != NULL);
        status_append_int(&row, words[2] != NULL);
    }
    p_lua_pushlstring(L, out, strlen(out));
    return 1;
}

/* gate.body_tree(runtime, depth) (diagnostic only, outside the digest: player 2 falls through a
 * station's interior after the map's Teleport while player 1 stands; which part of the room holds the floor, and in which
 * scene). The object and its children (X4's child table +0xa8, as pslot_listed walks it) down to depth (0: the object alone .. 3),
 * one entry each: "<depth>r<runtime>:<macro>:a<attention>:<part 0>/<part 1>", a part being the scene letter and motion of a
 * body blook_locate accepts plus its distance to where a body made now would be ("C0d0.0"), '-' for no record, or the
 * first check that refused a set record: o owner, x no XPhys body, i no body id (never added), s scene chain, c id
 * beyond the scene's count, b body slot / user data, each followed by the record's scene letter when it has one. */
#define BTREE_TEXT 3600u
#define BTREE_MAX 48u
static char blook_why(unsigned char *object, unsigned offset, char *scene_letter) {
    unsigned char *r, *xbody, *s = NULL, *system, *iface, *manager, *bodies, *b;
    unsigned char *owner, *userdata;
    uint32_t id, actual;
    uint64_t count;
    *scene_letter = 0;
    if (!join_read(object + offset, &r, 8) || !r) {
        return '-';
    }
    if (join_read(r + 0x18, &s, 8) && s) {
        *scene_letter = blook_scene_name(s);
    }
    if (!join_read(r, &owner, 8) || owner != object) {
        return 'o';
    }
    if (!join_read(r + 0x10, &xbody, 8) || !xbody) {
        return 'x';
    }
    if (!join_read(xbody + 8, &id, 4) || id == 0xffffffffu) {
        return 'i';
    }
    if (!s || !join_read(s + 0x20, &system, 8) || !system || !join_read(system + 0x1b8, &iface, 8) ||
        !iface || !join_read(iface + 8, &manager, 8) || !manager || !join_read(manager, &count, 8)) {
        return 's';
    }
    if ((id & 0x7fffffu) >= count || count > 0x800000u || !join_read(manager + 0x10, &bodies, 8) || !bodies) {
        return 'c';
    }
    if (!join_read(bodies + (id & 0x7fffffu) * 8u, &b, 8) || !b || ((uintptr_t)b & 1u) ||
        !join_read(b + 0x70, &actual, 4) || actual != id || !join_read(b + 0x50, &userdata, 8) ||
        userdata != r) {
        return 'b';
    }
    return 0;
}
static int btree_part(unsigned char *object, unsigned offset, char *out, size_t capacity) {
    char letter = 0;
    const char why = blook_why(object, offset, &letter);
    if (why) {
        return snprintf(out, capacity, "%c%c", why, letter ? letter : '_');
    }
    char full[300];
    blook_part(object, offset, "p", full, sizeof(full));
    const char *m = strstr(full, " m="), *d = strstr(full, " d=");
    return snprintf(out, capacity, "%c%c%s%s", full[2], m ? m[3] : '?', d ? "d" : "", d ? d + 3 : "");
}
static void btree_one(unsigned char *object, unsigned depth, unsigned limit, char *out, size_t capacity,
                      size_t *used, unsigned *entries) {
    if (*entries >= BTREE_MAX || *used + 200u >= capacity) {
        (*entries)++;
        return;
    }
    uint64_t runtime = 0;
    uint32_t level = 0;
    char macro[64], p0[48], p1[48];
    join_read(object + 8, &runtime, 8);
    x4_component_read_attention_at(object, &level, 4);
    if (!uirep_macro_name(object, macro, sizeof(macro))) {
        snprintf(macro, sizeof(macro), "?");
    }
    btree_part(object, 0x260u, p0, sizeof(p0));
    btree_part(object, 0x268u, p1, sizeof(p1));
    const int n = snprintf(out + *used, capacity - *used, "%s%ur%llu:%s:a%u:%s/%s", *used ? " " : "", depth,
                           (unsigned long long)runtime, macro, (unsigned)level, p0, p1);
    if (n > 0 && (size_t)n < capacity - *used) {
        *used += (size_t)n;
    }
    (*entries)++;
    if (depth >= limit) {
        return;
    }
    unsigned char *table = NULL, *begin = NULL, *end = NULL;
    if (!x4_component_read_children_at(object, &table, 8) || !table ||
        !x4_component_children_read_blocks_begin_at(table, &begin, 8) ||
        !x4_component_children_read_blocks_end_at(table, &end, 8) || !begin || end < begin ||
        (size_t)(end - begin) % 0x20u || (size_t)(end - begin) / 0x20u > PSLOT_KIDS_BUCKETS) {
        return;
    }
    for (unsigned char *bucket = begin; bucket < end; bucket += 0x20) {
        unsigned char *at = NULL, *last = NULL;
        if (!x4_component_children_block_read_begin_at(bucket, &at, 8) ||
            !x4_component_children_block_read_end_at(bucket, &last, 8) || !at || last < at ||
            (size_t)(last - at) % 8u || (size_t)(last - at) / 8u > PSLOT_KIDS_PER_BUCKET) {
            continue;
        }
        for (unsigned char *p = at; p < last; p += 8) {
            unsigned char *kid = NULL;
            if (read_local(p, &kid, 8) && kid) {
                btree_one(kid, depth + 1u, limit, out, capacity, used, entries);
            }
        }
    }
}
static int lua_body_tree(lua_State *L) {
    const double runtime = p_lua_tonumber(L, 1),
                 depth = p_lua_tonumber(L, 2);   /* no second argument: 0, the object alone */
    if (!accept_ui() || !isfinite(runtime) || runtime < 1 || runtime > 2199023255551.0 ||
        floor(runtime) != runtime || !(depth >= 0 && depth <= 3)) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned char *object = join_object((uint64_t)runtime);
    if (!object) {
        p_lua_pushnil(L);
        return 1;
    }
    static char out[BTREE_TEXT];
    size_t used = 0;
    unsigned entries = 0;
    out[0] = 0;
    btree_one(object, 0, (unsigned)depth, out, sizeof(out), &used, &entries);
    if (entries > BTREE_MAX || used + 200u >= sizeof(out)) {
        snprintf(out + used, sizeof(out) - used, " more=%u", entries);
    }
    p_lua_pushlstring(L, out, strlen(out));
    return 1;
}
/* The census alone cannot tell which part supports the player. Read the same controller, ground
 * and floor as the walking figure and lift do. The recorded floor can outlast actual contact. */
static int blook_floor(unsigned char *fpc, char *out, size_t capacity) {
    unsigned char *floor = NULL, *wrapper = NULL, *scene = NULL, ground = 0;
    uint64_t id = 0;
    float speed = 0, pose[3] = {0};
    char macro[64];
    if (!fpc || !x4_first_person_controller_read_on_ground_at(fpc, &ground, 1) || ground > 1 ||
        !x4_first_person_controller_read_vertical_speed_at(fpc, &speed, 4) || !isfinite(speed) ||
        !read_local(fpc + RFOOT_FPC_POSE, pose, sizeof(pose)) ||
        !x4_first_person_controller_read_floor_at(fpc, &floor, 8)) {
        return snprintf(out, capacity, "floor=unknown");
    }
    if (x4_first_person_controller_read_character_at(fpc, &wrapper, 8) && wrapper) {
        (void)read_local(wrapper + 8, &scene, 8);
    }
    if (floor) {
        (void)x4_component_read_runtime_id_at(floor, &id, 8);
    }
    if (!uirep_macro_name(floor, macro, sizeof(macro))) {
        snprintf(macro, sizeof(macro), "-");
    }
    return snprintf(out, capacity, "floor=r%llu:%s grounded=%u vy=%.2f fpc=%c:%.2f/%.2f/%.2f",
                    (unsigned long long)id, macro, (unsigned)ground, speed,
                    scene ? blook_scene_name(scene) : '-', pose[0], pose[1], pose[2]);
}
/* For each scene count the bodies owned by the requested subtree, grouped by owner. */
#define BCENSUS_OWNERS 64u
#define BCENSUS_SLOTS 300000u
static int bcensus_under(unsigned char *object, const unsigned char *root) {
    for (unsigned depth = 0; object && depth < 14; depth++) {
        if (object == root) {
            return 1;
        }
        if (!x4_component_read_parent_at(object, &object, 8)) {
            return 0;
        }
    }
    return 0;
}
typedef struct {
    unsigned char *owners[BCENSUS_OWNERS];
    unsigned counts[BCENSUS_OWNERS], motions[BCENSUS_OWNERS], kinds, total;
} bcensus_rows;

static void bcensus_collect(bcensus_rows *rows, unsigned char *bodies, uint64_t count,
                            const unsigned char *root) {
    for (uint64_t i = 0; i < count; i++) {
        unsigned char *b = NULL, *r = NULL, *owner = NULL, motion = 0xff;
        if (!read_local(bodies + i * 8u, &b, 8) || !b || ((uintptr_t)b & 1u) ||
            !x4_jolt_body_read_user_data_at(b, &r, 8) || !r ||
            !x4_physics_body_record_read_owner_at(r, &owner, 8) || !owner || !bcensus_under(owner, root)) {
            continue;
        }
        x4_jolt_body_read_motion_type_at(b, &motion, 1);
        ++rows->total;
        unsigned k = 0;
        while (k < rows->kinds && rows->owners[k] != owner) {
            k++;
        }
        if (k == rows->kinds) {
            if (rows->kinds == BCENSUS_OWNERS) {
                continue;
            }
            rows->owners[k] = owner;
            rows->counts[k] = 0;
            rows->motions[k] = motion;
            rows->kinds++;
        }
        rows->counts[k]++;
    }
}

static size_t bcensus_scene(unsigned char *scene, const unsigned char *root, char *out, size_t capacity,
                            size_t used) {
    unsigned char *system = NULL, *iface = NULL, *manager = NULL, *bodies = NULL;
    uint64_t count = 0;
    if (!x4_physics_scene_read_system_at(scene, &system, 8) || !system ||
        !x4_physics_system_read_body_interface_no_lock_lock_interface_at(system, &iface, 8) || !iface ||
        !x4_jolt_body_interface_read_manager_at(iface, &manager, 8) || !manager ||
        !x4_jolt_body_manager_read_bodies_size_at(manager, &count, 8) ||
        !x4_jolt_body_manager_read_bodies_at(manager, &bodies, 8) || !bodies) {
        return used;
    }
    if (count > BCENSUS_SLOTS) {
        count = BCENSUS_SLOTS;
    }
    bcensus_rows rows;
    rows.kinds = 0;
    rows.total = 0;
    bcensus_collect(&rows, bodies, count, root);
    const char letter = blook_scene_name(scene);
    for (unsigned k = 0; k < rows.kinds && used + 160u < capacity; k++) {
        uint64_t id = 0;
        char macro[64];
        join_read(rows.owners[k] + 8, &id, 8);
        if (!uirep_macro_name(rows.owners[k], macro, sizeof(macro))) {
            snprintf(macro, sizeof(macro), "?");
        }
        const int m = snprintf(out + used, capacity - used, "%s%c:r%llu:%s:%ux%u", used ? " " : "", letter,
                               (unsigned long long)id, macro, rows.motions[k], rows.counts[k]);
        if (m > 0 && (size_t)m < capacity - used) {
            used += (size_t)m;
        }
    }
    if (used + 40u < capacity) {
        const int m = snprintf(out + used, capacity - used, "%s%c=%u/%u", used ? " " : "", letter, rows.total,
                               rows.kinds);
        if (m > 0) {
            used += (size_t)m;
        }
    }
    return used;
}

static int lua_body_census(lua_State *L) {
    const double runtime = p_lua_tonumber(L, 1);
    if (!accept_ui() || !isfinite(runtime) || runtime < 1 || runtime > 2199023255551.0 ||
        floor(runtime) != runtime) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned char *root = join_object((uint64_t)runtime);
    if (!root) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned char *scenes[3 + VSC_EXTRA];
    unsigned n = 0;
    static const unsigned known[3] = {X4_RVA_PHYSICS_SCENE_MAIN, X4_RVA_PHYSICS_SCENE_CUTSCENE,
                                      X4_RVA_PHYSICS_SCENE_THIRD};
    for (unsigned i = 0; i < 3; i++) {
        unsigned char *p = NULL;
        if (read_local(X4P(known[i]), &p, 8) && p) {
            scenes[n++] = p;
        }
    }
    for (unsigned i = 0; i < VSC_EXTRA; i++) {
        if (vsc_extra[i]) {
            scenes[n++] = vsc_extra[i];
        }
    }
    static char out[BTREE_TEXT];
    size_t used = 0;
    out[0] = 0;
    const double slot = p_lua_tonumber(L, 2);
    if (slot >= 1 && slot <= PILOT_SLOTS && floor(slot) == slot) {
        const int m = blook_floor(rfoot_player_fpc((unsigned)slot), out, sizeof(out));
        if (m > 0 && (size_t)m < sizeof(out)) {
            used = (size_t)m;
        }
        if (used + 64u < sizeof(out)) {
#ifdef PTELE_ROOM_SUPPORT
            const long long calls = view_arrival.calls, raised = view_arrival.raised;
#else
            const long long calls = 0, raised = 0;
#endif
            const int nbytes =
                    snprintf(out + used, sizeof(out) - used, " arrival_views=%lld/%lld", calls, raised);
            if (nbytes > 0 && (size_t)nbytes < sizeof(out) - used) {
                used += (size_t)nbytes;
            }
        }
    }
    for (unsigned si = 0; si < n; si++) {
        used = bcensus_scene(scenes[si], root, out, sizeof(out), used);
    }
    p_lua_pushlstring(L, out, strlen(out));
    return 1;
}
