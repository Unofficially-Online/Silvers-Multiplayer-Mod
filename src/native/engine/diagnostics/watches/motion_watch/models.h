/* Motion watch, part: the flight models' fields. The Steering model's avoidance cache and constructor draws;
 * the Spline model's segment deques (their proxy and map pointers are per process), its scalar state and the
 * composite splines, hashed piece by piece. */

/* FNV-1a 32 of field groups (native_gate_motion_watch_digest and the spline fields). */
static uint32_t motion_fnv(uint32_t h, const void *data, size_t n) {
    const unsigned char *p = (const unsigned char *)data;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}
#define MOTION_FNV_BASIS 2166136261u
/* The spline model's stable fields: the segments, the rest of its state, the request deque, the obstacles. */
#define MOTION_SPLINE_VTABLE 0x2c4f480u
/* A route segment's spline: Math::CompositeSpline<5> (0x50 bytes): +8 its length, +0x10/+0x18 a vector of
 * 0xa0-byte pieces, each a 16-byte head and a Math::BezierSpline at +0x10 (vtable, +8 length, eight vectors
 * +0x10 .. +0x8f), +0x28/+0x30 a vector of 8-byte parameters. The hash walks the pieces: the vectors'
 * pointers are per process. */
#define MOTION_SPLINE_SEGMENT 0x2b6c6d0u /* Math::CompositeSpline<5> */
#define MOTION_SPLINE_PIECE 0xa0u
#define MOTION_SPLINE_PIECES_MAX 256u
#define MOTION_SPLINE_BEZIER 0x2a84ef8u /* Math::BezierSpline */
#define MOTION_SPLINE_SEGMENTS_MAX 1024u
#define MOTION_SPLINE_POINTS_MAX 4096u
#define MOTION_LINEAR_VTABLE 0x2c4f610u
/* The Steering model determinism/flight/flight.h hooks (FLIGHT_ENTRY-0x70): a fixture's, a driven pilot slot
 * ship's (the occupied ship flown by the Agent while controls are parked) and the class the motion watch
 * tests use. */
#define MOTION_FLIGHT_VTABLE 0x2c4e9c8u
/* Its avoidance cache (time +0x88, vector of 0x80-byte contacts +0x90/+0x98) and the two constructor draws
 * (+0x33c azimuth, +0x340 polar; determinism/flight/flight.h keys them for fixtures only). Obstacles
 * 0xffffffff: unreadable. The full row adds the first MOTION_FLIGHT_CONTACTS contacts raw (contacts=), not
 * the digest: a contact's layout is not known and may hold per-process pointers. */
#define MOTION_FLIGHT_CONTACTS 4u
/* And every contact's FNV-1a 32 of its 0x80 bytes, up to MOTION_FLIGHT_CONTACT_FNV, in the cache's order
 * (contact_fnv=). */
#define MOTION_FLIGHT_CONTACT_FNV 64u
/* The Steering model's fields of a row (flight=, contacts=, contact_fnv=). */
static void motion_flight_fields(const unsigned char *model, motion_watch_row_t *r) {
    unsigned char *begin = NULL, *end = NULL;
    r->flight_obstacles = 0xffffffffu;
    r->flight_avoid_time = 0;
    memset(r->flight_angles, 0, 8);
    r->flight_contacts_n = 0;
    r->flight_contact_fnv_n = 0;
    if (!read_local(model + 0x88, &r->flight_avoid_time, 8) || !read_local(model + 0x90, &begin, 8) ||
        !read_local(model + 0x98, &end, 8) || end < begin || (size_t)(end - begin) % 0x80 ||
        (size_t)(end - begin) / 0x80 > 65536 || !read_local(model + 0x33c, r->flight_angles, 8)) {
        r->flight_avoid_time = 0;
        memset(r->flight_angles, 0, 8);
        return;
    }
    r->flight_obstacles = (uint32_t)((size_t)(end - begin) / 0x80);
    for (uint32_t k = 0; k < r->flight_obstacles && k < MOTION_FLIGHT_CONTACTS; k++) {
        if (!read_local(begin + (size_t)k * 0x80u, r->flight_contacts[k], 0x80)) {
            break;
        }
        r->flight_contacts_n = k + 1u;
    }
    for (uint32_t k = 0; k < r->flight_obstacles && k < MOTION_FLIGHT_CONTACT_FNV; k++) {
        unsigned char contact[0x80];
        if (!read_local(begin + (size_t)k * 0x80u, contact, 0x80)) {
            break;
        }
        r->flight_contact_fnv[k] = motion_fnv(MOTION_FNV_BASIS, contact, 0x80);
        r->flight_contact_fnv_n = k + 1u;
    }
}
/* A vector {begin, end} of `stride`-byte entries: its count, 0 when empty, 0xffffffff when it does not
 * read. */
static uint32_t motion_spline_vector(const unsigned char *at, size_t stride, unsigned char **begin) {
    unsigned char *e = NULL;
    *begin = NULL;
    memcpy(begin, at, 8);
    memcpy(&e, at + 8, 8);
    if (!*begin && !e) {
        return 0;
    }
    if (!*begin || e < *begin || (size_t)(e - *begin) % stride ||
        (size_t)(e - *begin) / stride > MOTION_SPLINE_PIECES_MAX) {
        return 0xffffffffu;
    }
    return (uint32_t)((size_t)(e - *begin) / stride);
}
/* A composite spline (its 0x50 bytes already read): length, pieces (each piece's spline type, length and
 * eight vectors, lanes 0-2), parameters (each entry's float). */
static uint32_t motion_spline_composite(uint32_t h, const unsigned char b[0x50]) {
    h = motion_fnv(h, b + 8, 4);
    unsigned char *pieces, *params;
    const uint32_t n = motion_spline_vector(b + 0x10, MOTION_SPLINE_PIECE, &pieces),
                   m = motion_spline_vector(b + 0x28, 8, &params);
    h = motion_fnv(h, &n, 4);
    h = motion_fnv(h, &m, 4);
    for (uint32_t k = 0; n != 0xffffffffu && k < n; k++) {
        unsigned char p[MOTION_SPLINE_PIECE];
        void *vt = NULL;
        uint32_t type = 0xffffffffu;
        if (read_local(pieces + (size_t)k * MOTION_SPLINE_PIECE, p, sizeof(p))) {
            memcpy(&vt, p + 0x10, 8);
            type = motion_watch_rva(vt);
        }
        h = motion_fnv(h, &type, 4);
        if (type == 0xffffffffu) {
            continue;
        }
        h = motion_fnv(h, p + 0x18, 4);
        for (unsigned j = 0; j < 8; j++) {
            h = motion_fnv(h, p + 0x20 + 16 * j, 12);
        }
    }
    for (uint32_t k = 0; m != 0xffffffffu && k < m; k++) {
        uint32_t f = 0xffffffffu;
        if (!read_local(params + 8 * k, &f, 4)) {
            f = 0xffffffffu;
        }
        h = motion_fnv(h, &f, 4);
    }
    return h;
}
/* A segment's spline: its type, and for the composite its contents; the type alone for another class. */
static uint32_t motion_spline_bezier(uint32_t h, const unsigned char *segment) {
    unsigned char b[0x50];
    void *vt = NULL;
    uint32_t type = 0xffffffffu;
    if (segment && read_local(segment, b, sizeof(b))) {
        memcpy(&vt, b, 8);
        type = motion_watch_rva(vt);
    }
    h = motion_fnv(h, &type, 4);
    if (type != MOTION_SPLINE_SEGMENT) {
        return h;
    }
    return motion_spline_composite(h, b);
}
/* One segment deque (+0x70 or +0x98): size, then each entry in order; 0 when the layout does not read. */
static int motion_spline_deque(const unsigned char *model, unsigned at, uint32_t *count, uint32_t *h) {
    uint64_t q[5];
    if (!read_local(model + at, q, sizeof(q))) {
        return 0;
    }
    const uint64_t map = q[1], mapsize = q[2], off = q[3], size = q[4];
    *count = (uint32_t)(size > 0xffffffffULL ? 0xffffffffu : size);
    *h = motion_fnv(*h, &size, 8);
    if (!size) {
        return 1;
    }
    if (!map || !mapsize || mapsize > 0x100000u || (mapsize & (mapsize - 1)) || size > mapsize ||
        size > MOTION_SPLINE_SEGMENTS_MAX) {
        return 0;
    }
    for (uint64_t i = 0; i < size; i++) {
        unsigned char *entry = NULL, e[0x46], *segment = NULL;
        if (!read_local((const void *)(uintptr_t)(map + 8 * ((off + i) & (mapsize - 1))), &entry, 8) ||
            !entry || !read_local(entry, e, sizeof(e))) {
            return 0;
        }
        memcpy(&segment, e, 8);
        for (unsigned k = 0; k < 3; k++) {
            *h = motion_fnv(*h, e + 0x10 + 16 * k, 12);
        }
        *h = motion_fnv(*h, e + 0x40, 6);
        *h = motion_spline_bezier(*h, segment);
    }
    return 1;
}
/* Both deques: counts and one hash (MOTION_FNV_BASIS chained A then B). */
static int motion_spline_segments(const unsigned char *model, uint32_t count[2], uint32_t *h) {
    *h = MOTION_FNV_BASIS;
    return motion_spline_deque(model, 0x70, &count[0], h) && motion_spline_deque(model, 0x98, &count[1], h);
}
/* The scalar and vector state besides the segments; vectors lanes 0-2. */
static int motion_spline_core(const unsigned char *model, uint32_t *h) {
    unsigned char m[0x4c0];
    if (!read_local(model, m, sizeof(m))) {
        return 0;
    }
    *h = MOTION_FNV_BASIS;
    *h = motion_fnv(*h, m + 0xc0, 12);
    *h = motion_fnv(*h, m + 0xd0, 16);
    *h = motion_fnv(*h, m + 0xe0, 12);
    *h = motion_fnv(*h, m + 0x110, 3);
    *h = motion_fnv(*h, m + 0x118, 8);
    *h = motion_fnv(*h, m + 0x150, 1);
    for (unsigned b = 0; b < 2; b++) {
        const unsigned char *z = m + 0x158 + 0x50 * b;
        void *vt;
        uint32_t type;
        memcpy(&vt, z, 8);
        type = motion_watch_rva(vt);
        *h = motion_fnv(*h, &type, 4);
        if (type == MOTION_SPLINE_SEGMENT) {
            *h = motion_spline_composite(*h, z); /* the model's own composites (the ctor's 0xeb5060) */
        }
    }
    *h = motion_fnv(*h, m + 0x218, 4);
    for (unsigned k = 0; k < 4; k++) {
        *h = motion_fnv(*h, m + 0x220 + 16 * k, 12);
        *h = motion_fnv(*h, m + 0x450 + 16 * k, 12);
    }
    *h = motion_fnv(*h, m + 0x424, 1);
    *h = motion_fnv(*h, m + 0x490, 0x30);
    return 1;
}
/* The spline fields of a row (flag 4096 when all read). */
static void motion_spline_fields(const unsigned char *model, motion_watch_row_t *r) {
    unsigned char *begin = NULL, *end = NULL;
    uint64_t requests = 0;
    int ok = 1;
    ok &= motion_spline_segments(model, r->spline_count, &r->spline_segments);
    ok &= motion_spline_core(model, &r->spline_core);
    ok &= read_local(model + 0xd0, r->spline_progress, 16);
    ok &= read_local(model + 0x448, &requests, 8) && requests <= 0xffffffffULL;
    r->spline_requests = (uint32_t)requests;
    ok &= read_local(model + 0xf0, &begin, 8) && read_local(model + 0xf8, &end, 8) && end >= begin &&
          !((size_t)(end - begin) % 0x80) && read_local(model + 0x108, &r->spline_obstacle_time, 8);
    r->spline_obstacles = ok ? (uint32_t)((size_t)(end - begin) / 0x80) : 0;
    if (ok) {
        r->flags |= 4096;
    }
}
