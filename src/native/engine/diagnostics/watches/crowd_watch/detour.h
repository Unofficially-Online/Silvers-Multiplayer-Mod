/* Crowd watch, part: a Detour polygon of the corridor, read off the nav query's mesh. */

/* The polygon's flags and one letter per edge into out; for the first one, whether at lies inside it and its
 * corners (cwatch_verts). "?" or a word when a read fails. */
static void cwatch_poly_note(const unsigned char *crowd, uint32_t ref, unsigned incl, unsigned excl,
                             const float *at, char *out, size_t cap, int *inside) {
    const unsigned char *query = NULL, *mesh = NULL, *tiles = NULL, *tile = NULL, *polys = NULL,
                        *verts = NULL, *links = NULL, *header = NULL;
    uint32_t maxtiles = 0, saltbits = 0, tilebits = 0, polybits = 0, salt = 0, firstlink = 0, npolys = 0;
    unsigned char poly[0x20];
    snprintf(out, cap, "-");
    if (inside) {
        *inside = -1;
    }
    if (!ref) {
        return;
    }
    if (!sample_read(crowd + 0x13c8, &query, 8) || !query || !sample_read(query, &mesh, 8) || !mesh ||
        !sample_read(mesh + 0x30, &maxtiles, 4) || !sample_read(mesh + 0x50, &tiles, 8) ||
        !sample_read(mesh + 0x58, &saltbits, 4) || !sample_read(mesh + 0x5c, &tilebits, 4) ||
        !sample_read(mesh + 0x60, &polybits, 4) || !tiles || tilebits > 31 || polybits > 31 ||
        saltbits > 31) {
        snprintf(out, cap, "?");
        return;
    }
    const uint32_t it = (ref >> polybits) & ((1u << tilebits) - 1u), ip = ref & ((1u << polybits) - 1u),
                   rs = (ref >> (polybits + tilebits)) & ((1u << saltbits) - 1u);
    if (it >= maxtiles) {
        snprintf(out, cap, "tile");
        return;
    }
    tile = tiles + (size_t)it * 0x68;
    if (!sample_read(tile, &salt, 4) || !sample_read(tile + 8, &header, 8) ||
        !sample_read(tile + 0x10, &polys, 8) || !sample_read(tile + 0x18, &verts, 8) ||
        !sample_read(tile + 0x20, &links, 8)) {
        snprintf(out, cap, "?");
        return;
    }
    if (salt != rs || !header) {
        snprintf(out, cap, "salt");
        return;
    }
    if (!sample_read(header + 0x18, &npolys, 4) || ip >= npolys || !polys ||
        !sample_read(polys + (size_t)ip * 0x20, poly, 0x20)) {
        snprintf(out, cap, "poly");
        return;
    }
    uint16_t flags = 0, neis[6];
    memcpy(&flags, poly + 0x1c, 2);
    memcpy(neis, poly + 0x10, 12);
    memcpy(&firstlink, poly, 4);
    const unsigned nv = poly[0x1e] > 6 ? 6 : poly[0x1e];
    /* per edge: w a wall, i/I an inner neighbour (I: the filter refuses it), e/E a tile border with a link
     * (E: refused), x one without */
    char edges[8];
    unsigned n = 0;
    for (unsigned j = 0; j < nv; j++) {
        const uint16_t ne = neis[j];
        char c = 'w';
        if (ne & 0x8000) {
            c = 'x';
            uint32_t k = firstlink;
            for (unsigned guard = 0; k != 0xffffffffu && links && guard < 64; guard++) {
                unsigned char link[12];
                uint32_t lref = 0, next = 0;
                if (!sample_read(links + (size_t)k * 12, link, 12)) {
                    break;
                }
                memcpy(&lref, link, 4);
                memcpy(&next, link + 4, 4);
                if (link[8] == j && lref) {
                    const uint32_t lt = (lref >> polybits) & ((1u << tilebits) - 1u),
                                   lp = lref & ((1u << polybits) - 1u);
                    const unsigned char *lpolys = NULL;
                    uint16_t lf = 0;
                    c = 'e';
                    if (lt < maxtiles && sample_read(tiles + (size_t)lt * 0x68 + 0x10, &lpolys, 8) &&
                        lpolys && sample_read(lpolys + (size_t)lp * 0x20 + 0x1c, &lf, 2) &&
                        (!(lf & incl) || (lf & excl))) {
                        c = 'E';
                    }
                    break;
                }
                k = next;
            }
        } else if (ne) {
            uint16_t nf = 0;
            c = 'i';
            if (sample_read(polys + (size_t)(ne - 1) * 0x20 + 0x1c, &nf, 2) &&
                (!(nf & incl) || (nf & excl))) {
                c = 'I';
            }
        }
        edges[n++] = c;
    }
    edges[n] = 0;
    /* the corridor's place in the polygon, 2D (x, z) as Detour tests it */
    if (inside && at && verts && nv >= 3) {
        float v[6][3];
        int ok = 1, in = 0;
        uint16_t idx[6];
        memcpy(idx, poly + 4, 12);
        for (unsigned j = 0; j < nv && ok; j++) {
            ok = sample_read(verts + (size_t)idx[j] * 12, v[j], 12);
        }
        if (ok) {
            for (unsigned i = 0, j = nv - 1; i < nv; j = i++) {
                if (((v[i][2] > at[2]) != (v[j][2] > at[2])) &&
                    (at[0] < (v[j][0] - v[i][0]) * (at[2] - v[i][2]) / (v[j][2] - v[i][2]) + v[i][0])) {
                    in = !in;
                }
            }
            *inside = in;
            size_t w = 0;
            cwatch_verts[0] = 0;
            for (unsigned j = 0; j < nv && w < sizeof(cwatch_verts) - 24; j++) {
                w += (size_t)snprintf(cwatch_verts + w, sizeof(cwatch_verts) - w, "%s%.3f,%.3f", j ? ";" : "",
                                      (double)v[j][0], (double)v[j][2]);
            }
        }
    }
    snprintf(out, cap, "%x:%s", (unsigned)flags, edges);
}
