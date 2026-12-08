/* Body mass: a census of ships' second physics bodies against Jolt's mass fallback (diagnostic, read only).
 * It checks the value the Linux gate's native_gate_body1_mass gives these bodies when they are made.
 * A second body made while its compound is empty gets Jolt's sphere fallback: inverse inertia 2.5
 * times the inverse mass, identity rotation. Shared by both gates; each passes its own checked reader.
 * Turn on: native_gate_body_diag (off by default; BODY1_MASS_CENSUS rows).
 * Limits: bit-exact words, not float equality. History: docs/native/history/body_mass.md */

/* Entry points: Lua gate.body1_mass_census (UI thread), the Linux gate.
 *   body_mass_manager(read, object, record, offset)   the Jolt body manager behind a ship's physics record
 *   body_mass_census(read, manager, &census)          count the manager's bodies
 *   body_mass_census_text(&census, out, capacity)     the census as the row's text
 * The Lua methods are in determinism/physics/lua/body_mass_lua.h. */

/* Counts of the census.
 *   bodies, dynamic   all bodies of the manager; the dynamic ones
 *   seen              dynamic bodies of X4's defined-mass shape whose mass was fixed at creation
 *   fallback, differ  of those seen: with the sphere fallback for their own mass, and without it
 *   updated           bodies of that shape whose mass follows their parts (not compared)
 *   unreadable        bodies whose words could not be read */

/* ---- The fallback test ---- */

typedef int (*body_mass_read_fn)(const void *source, void *dest, size_t bytes);
typedef struct {
    uint64_t bodies, dynamic, seen, fallback, differ, updated, unreadable;
} body_mass_census_t;
/* 1 when the inverse-inertia and rotation words are the fallback for that inverse mass. */
static int body_mass_is_fallback(const uint32_t words[8], uint32_t inv_mass_bits) {
    float inv_mass, f;
    uint32_t lane;
    memcpy(&inv_mass, &inv_mass_bits, 4);
    f = 2.5f * inv_mass;
    memcpy(&lane, &f, 4);
    return words[0] == lane && words[1] == lane && words[2] == lane && words[3] == lane && words[4] == 0u &&
           words[5] == 0u && words[6] == 0u && words[7] == 0x3f800000u;
}

/* ---- The census ---- */

/* The body manager behind a ship's physics record, by body_state's path. The interface's offset differs
 * per gate. */
static unsigned char *body_mass_manager(body_mass_read_fn read, const void *object,
                                        const unsigned char *record, unsigned iface_offset) {
    unsigned char *scene = NULL, *system = NULL, *iface = NULL, *manager = NULL;
    const void *owner = NULL;
    if (!record || !read(record, &owner, 8) || owner != object || !read(record + 0x18, &scene, 8) || !scene ||
        !read(scene + 0x20, &system, 8) || !system || !read(system + iface_offset, &iface, 8) || !iface ||
        !read(iface + 8, &manager, 8)) {
        return NULL;
    }
    return manager;
}

/* A free slot of the manager's body array holds an odd value. */
static int body_mass_census(body_mass_read_fn read, const unsigned char *manager, body_mass_census_t *c) {
    uint64_t count = 0;
    unsigned char *bodies = NULL;
    memset(c, 0, sizeof(*c));
    if (!manager || !read(manager, &count, 8) || count > 0x800000u || !read(manager + 0x10, &bodies, 8) ||
        (count && !bodies)) {
        return 0;
    }
    for (uint64_t i = 0; i < count; i++) {
        unsigned char *body = NULL, *shape = NULL, *inner = NULL, *motion = NULL, *record = NULL, kind = 0,
                      fixed = 0, ts[2], is[2];
        uint32_t words[8], inv_mass;
        if (!read(bodies + i * 8u, &body, 8)) {
            c->unreadable++;
            continue;
        }
        if (!body || ((uintptr_t)body & 1u)) {
            continue;
        }
        c->bodies++;
        if (!read(body + 0x78, &kind, 1)) {
            c->unreadable++;
            continue;
        }
        if (kind != 2) {
            continue; /* EMotionType::Dynamic */
        }
        c->dynamic++;
        if (!read(body + 0x40, &shape, 8) || !shape || !read(shape + 0x18, ts, 2)) {
            c->unreadable++;
            continue;
        }
        if (ts[0] != 2 || ts[1] != 0x11) {
            continue;
        }
        if (!read(shape + 0x20, &inner, 8) || !inner || !read(inner + 0x18, is, 2)) {
            c->unreadable++;
            continue;
        }
        if (is[0] != 1 || is[1] != 8) {
            continue;
        }
        if (!read(body + 0x50, &record, 8) || !record || !read(record + 0x3a, &fixed, 1)) {
            c->unreadable++;
            continue;
        }
        if (fixed != 1) {
            c->updated++;
            continue;
        }
        if (!read(body + 0x48, &motion, 8) || !motion || !read(motion + 0x20, words, 32) ||
            !read(motion + 0x58, &inv_mass, 4)) {
            c->unreadable++;
            continue;
        }
        c->seen++;
        if (body_mass_is_fallback(words, inv_mass)) {
            c->fallback++;
        } else {
            c->differ++;
        }
    }
    return 1;
}

/* ---- The row ---- */

static int body_mass_census_text(const body_mass_census_t *c, char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_u64(&row, "bodies", c->bodies);
    status_u64(&row, "dynamic", c->dynamic);
    status_u64(&row, "seen", c->seen);
    status_u64(&row, "fallback", c->fallback);
    status_u64(&row, "differ", c->differ);
    status_u64(&row, "updated", c->updated);
    status_u64(&row, "unreadable", c->unreadable);
    return status_length(&row);
}
