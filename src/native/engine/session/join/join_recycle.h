/* Require the fewest records that can hold the length and the exact RRCS payload. */
static const unsigned char *join_rrcs_bytes(const join_tables *t, size_t *length) {
    if (!t->nrrcs || !t->rrcs) {
        return NULL;
    }
    const size_t room = (size_t)t->nrrcs * sizeof(*t->rrcs);
    uint64_t n;
    memcpy(&n, t->rrcs, 8);
    if (n < 4u || n > room - 8u || room - 8u - n >= sizeof(*t->rrcs)) {
        return NULL;
    }
    const unsigned char *b = (const unsigned char *)t->rrcs;
    for (size_t i = 8u + (size_t)n; i < room; i++) {
        if (b[i]) {
            return NULL;
        }
    }
    *length = (size_t)n;
    return b + 8;
}
/* The saver: rrc_join_export's bytes into RRCS records. 0: too large or out of memory. */
static int join_rrcs_pack(join_tables *t, const unsigned char *bytes, size_t n) {
    const size_t records = (8u + n + sizeof(join_rrcs_rec) - 1u) / sizeof(join_rrcs_rec);
    if (!n || records > JOIN_MAX_RECORDS) {
        return 0;
    }
    join_rrcs_rec *r = calloc(records, sizeof(*r));
    if (!r) {
        return 0;
    }
    const uint64_t length = n;
    memcpy(r, &length, 8);
    memcpy((unsigned char *)r + 8, bytes, n);
    free(t->rrcs);
    t->rrcs = r;
    t->nrrcs = (uint32_t)records;
    return 1;
}
