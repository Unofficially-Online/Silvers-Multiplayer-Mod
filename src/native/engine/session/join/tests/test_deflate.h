/* Deflate tests (session/join/deflate.h, synthetic): the gzip writer against a small reader of its own
 * (stored, fixed and dynamic blocks, written for this test), on inputs that hit its edges: empty, one byte,
 * text, random bytes, long runs, matches at the window's end, many chunks on several threads, short
 * overlapping matches (the lazy step). Python's gzip read the writer's output of a 306 MB save XML exactly:
 * 25.5 MB, 1.4 s on one thread, 0.23 s on six. */
typedef struct {
    const unsigned char *p;
    size_t n, at;
    uint64_t bits;
    unsigned nb;
} tgz_in;
static int tgz_need(tgz_in *s, unsigned count) {
    while (s->nb < count) {
        if (s->at >= s->n) {
            return 0;
        }
        s->bits |= (uint64_t)s->p[s->at++] << s->nb;
        s->nb += 8;
    }
    return 1;
}
static int tgz_get(tgz_in *s, unsigned count, unsigned *v) {
    if (!tgz_need(s, count)) {
        return 0;
    }
    *v = (unsigned)(s->bits & ((1ull << count) - 1u));
    s->bits >>= count;
    s->nb -= count;
    return 1;
}
typedef struct {
    uint16_t count[16], symbol[320];
} tgz_huff;
/* canonical decoding tables; 0 for an over-subscribed code */
static int tgz_build(tgz_huff *h, const uint8_t *len, unsigned n) {
    uint16_t offs[16];
    memset(h->count, 0, sizeof(h->count));
    for (unsigned i = 0; i < n; i++) {
        h->count[len[i]]++;
    }
    int left = 1;
    for (unsigned b = 1; b < 16; b++) {
        left <<= 1;
        left -= h->count[b];
        if (left < 0) {
            return 0;
        }
    }
    offs[1] = 0;
    for (unsigned b = 1; b < 15; b++) {
        offs[b + 1] = (uint16_t)(offs[b] + h->count[b]);
    }
    for (unsigned i = 0; i < n; i++) {
        if (len[i]) {
            h->symbol[offs[len[i]]++] = (uint16_t)i;
        }
    }
    return 1;
}
static int tgz_decode(tgz_in *s, const tgz_huff *h, unsigned *sym) {
    int code = 0, first = 0, index = 0;
    for (unsigned b = 1; b < 16; b++) {
        unsigned bit;
        if (!tgz_get(s, 1, &bit)) {
            return 0;
        }
        code |= (int)bit;
        const int count = h->count[b];
        if (code - count < first) {
            *sym = h->symbol[index + (code - first)];
            return 1;
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return 0;
}
static const uint16_t tgz_lbase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                       31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t tgz_lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                     2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t tgz_dbase[30] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                       33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                       1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t tgz_dext[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                     6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
/* gzip bytes -> out (malloc'd); 1 when the stream, its CRC-32 and its size are whole */
static int tgz_gunzip(const unsigned char *gz, size_t n, unsigned char **out, size_t *outn) {
    if (n < 18 || gz[0] != 0x1f || gz[1] != 0x8b || gz[2] != 8 || gz[3]) {
        return 0;
    }
    tgz_in s = {gz, n - 8, 10, 0, 0};
    size_t cap = 1024, size = 0;
    unsigned char *o = malloc(cap);
    unsigned final = 0;
    if (!o) {
        return 0;
    }
    while (!final) {
        unsigned type;
        if (!tgz_get(&s, 1, &final) || !tgz_get(&s, 2, &type)) {
            goto bad;
        }
        if (type == 0) {
            s.bits = 0;
            s.nb = 0;
            if (s.at + 4 > s.n) {
                goto bad;
            }
            const unsigned len = gz[s.at] | gz[s.at + 1] << 8, nlen = gz[s.at + 2] | gz[s.at + 3] << 8;
            s.at += 4;
            if ((len ^ 0xffffu) != nlen || s.at + len > s.n) {
                goto bad;
            }
            while (size + len > cap) {
                cap *= 2;
                o = realloc(o, cap);
                if (!o) {
                    return 0;
                }
            }
            memcpy(o + size, gz + s.at, len);
            size += len;
            s.at += len;
            continue;
        }
        tgz_huff lh, dh;
        uint8_t lens[320];
        if (type == 1) {
            for (unsigned i = 0; i < 288; i++) {
                lens[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            }
            for (unsigned i = 0; i < 30; i++) {
                lens[288 + i] = 5;
            }
            if (!tgz_build(&lh, lens, 288) || !tgz_build(&dh, lens + 288, 30)) {
                goto bad;
            }
        } else if (type == 2) {
            unsigned hlit, hdist, hclen, v;
            uint8_t cl[19] = {0};
            tgz_huff ch;
            if (!tgz_get(&s, 5, &hlit) || !tgz_get(&s, 5, &hdist) || !tgz_get(&s, 4, &hclen)) {
                goto bad;
            }
            hlit += 257;
            hdist += 1;
            hclen += 4;
            if (hlit > 286 || hdist > 30) {
                goto bad;
            }
            for (unsigned k = 0; k < hclen; k++) {
                if (!tgz_get(&s, 3, &v)) {
                    goto bad;
                }
                cl[gzd_cl_order[k]] = (uint8_t)v;
            }
            if (!tgz_build(&ch, cl, 19)) {
                goto bad;
            }
            for (unsigned i = 0; i < hlit + hdist;) {
                unsigned sym, rep = 0, val = 0;
                if (!tgz_decode(&s, &ch, &sym)) {
                    goto bad;
                }
                if (sym < 16) {
                    lens[i++] = (uint8_t)sym;
                    continue;
                }
                if (sym == 16) {
                    if (!i || !tgz_get(&s, 2, &rep)) {
                        goto bad;
                    }
                    rep += 3;
                    val = lens[i - 1];
                } else if (sym == 17) {
                    if (!tgz_get(&s, 3, &rep)) {
                        goto bad;
                    }
                    rep += 3;
                } else {
                    if (!tgz_get(&s, 7, &rep)) {
                        goto bad;
                    }
                    rep += 11;
                }
                if (i + rep > hlit + hdist) {
                    goto bad;
                }
                while (rep--) {
                    lens[i++] = (uint8_t)val;
                }
            }
            if (!lens[256] || !tgz_build(&lh, lens, hlit) || !tgz_build(&dh, lens + hlit, hdist)) {
                goto bad;
            }
        } else {
            goto bad;
        }
        for (;;) {
            unsigned sym;
            if (!tgz_decode(&s, &lh, &sym)) {
                goto bad;
            }
            if (sym == 256) {
                break;
            }
            if (size + 258 > cap) {
                cap *= 2;
                o = realloc(o, cap);
                if (!o) {
                    return 0;
                }
            }
            if (sym < 256) {
                o[size++] = (unsigned char)sym;
                continue;
            }
            sym -= 257;
            if (sym >= 29) {
                goto bad;
            }
            unsigned e = 0, ds, de = 0;
            if (!tgz_get(&s, tgz_lext[sym], &e)) {
                goto bad;
            }
            const unsigned len = tgz_lbase[sym] + e;
            if (!tgz_decode(&s, &dh, &ds) || ds >= 30 || !tgz_get(&s, tgz_dext[ds], &de)) {
                goto bad;
            }
            const size_t dist = tgz_dbase[ds] + de;
            if (dist > size || dist > 32768) {
                goto bad;
            }
            for (unsigned k = 0; k < len; k++) {
                o[size] = o[size - dist];
                size++;
            }
        }
    }
    {
        uint32_t crc, isize;
        memcpy(&crc, gz + n - 8, 4);
        memcpy(&isize, gz + n - 4, 4);
        if (s.at != n - 8 || crc != gzd_crc(0, o, size) || isize != (uint32_t)size) {
            goto bad;
        }
    }
    *out = o;
    *outn = size;
    return 1;
bad:
    free(o);
    return 0;
}
static void tgz_round(const unsigned char *in, size_t n, unsigned threads, size_t *packed) {
    gzd_out z;
    unsigned char *back = NULL;
    size_t backn = 0;
    assert(gzd_gzip(in, n, threads, &z));
    assert(tgz_gunzip(z.data, z.size, &back, &backn));
    assert(backn == n && (!n || !memcmp(back, in, n)));
    if (packed) {
        *packed = z.size;
    }
    free(back);
    free(z.data);
}
static void test_deflate(void) {
    const size_t big = 3u << 20;
    unsigned char *buf = malloc(big);
    uint64_t r = 0x9e3779b97f4a7c15ull;
    size_t packed = 0;
    assert(buf);
    tgz_round(NULL, 0, 1, NULL);
    tgz_round((const unsigned char *)"x", 1, 4, NULL);
    tgz_round((const unsigned char *)"abcabcabcabc", 12, 1, NULL);
    for (size_t i = 0; i < big; i++) {
        r ^= r << 13;
        r ^= r >> 7;
        r ^= r << 17;
        buf[i] = (unsigned char)r;
    }
    tgz_round(buf, big, 4, &packed);
    assert(packed > big && packed < big + big / 64); /* random bytes: stored as literals, barely larger */
    memset(buf, 0, big);
    tgz_round(buf, big, 3, &packed);
    assert(packed < big / 200); /* one long run */
    /* XML-like text: repeats near and far (beyond the window too), every length and distance symbol on the
     * way */
    size_t at = 0;
    unsigned id = 0;
    while (at + 200 < big) {
        at += (size_t)snprintf(
                (char *)buf + at, 200,
                "<component class=\"ship_s\" macro=\"ship_arg_s_%u\" id=\"[0x%x]\" owner=\"argon\">%c",
                id % 97u, id * 2654435761u, (id % 13u) ? '\n' : ' ');
        id++;
        if (id % 41u == 0) {
            r ^= r << 13;
            r ^= r >> 7;
            r ^= r << 17;
            const size_t back = (size_t)(r % (at < 40000u ? at : 40000u)) + 1u,
                         len = (size_t)(r >> 32) % 300u;
            for (size_t k = 0; k < len && at + 1 < big && back <= at; k++, at++) {
                buf[at] = buf[at - back];
            }
        }
    }
    const size_t chunk = gzd_chunk_bytes;
    gzd_chunk_bytes = 100000u;
    tgz_round(buf, at, 4, &packed);
    assert(packed < at / 4); /* 30 chunks on four threads */
    gzd_chunk_bytes = at;
    tgz_round(buf, at, 1, NULL); /* one chunk, one thread */
    gzd_chunk_bytes = 1u;
    tgz_round(buf, 300, 2, NULL); /* a chunk per byte */
    /* four letters at random: short matches overlap everywhere, the lazy step's choice at most positions */
    for (size_t i = 0; i < 300000; i++) {
        r ^= r << 13;
        r ^= r >> 7;
        r ^= r << 17;
        buf[i] = (unsigned char)("acgt"[r & 3u]);
    }
    gzd_chunk_bytes = 65536u;
    tgz_round(buf, 300000, 3, &packed);
    assert(packed < 300000u / 3u);
    gzd_chunk_bytes = chunk;
    /* a match at the window's far end and the longest match */
    memset(buf, 'a', 70000);
    for (size_t i = 0; i < 70000; i += 32767) {
        buf[i] = 'b';
    }
    tgz_round(buf, 70000, 1, NULL);
    free(buf);
    printf("deflate: ok\n");
}
