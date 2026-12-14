/* Hit claims, part: the claim codec. One claim's bytes, the hits payload, a projectile's key. */

static uint64_t hit_projectile_key(uint64_t tick, uint64_t shooter, unsigned weapon, unsigned ordinal) {
    return lockstep_seed(HIT_PROJECTILE_DOMAIN, tick, shooter, weapon, ordinal, 0) | 1u;
}
static void hit_claim_encode(const hit_claim *c, unsigned char out[HIT_CLAIM_BYTES]) {
    memset(out, 0, HIT_CLAIM_BYTES);
    out[0] = (unsigned char)(HIT_CLAIM_VERSION << 4 | c->kind);
    out[1] = (unsigned char)c->flags;
    out[2] = (unsigned char)c->observe16;
    out[3] = (unsigned char)(c->observe16 >> 8);
    for (unsigned i = 0; i < 8; i++) {
        out[4 + i] = (unsigned char)(c->projectile >> (8 * i));
        out[12 + i] = (unsigned char)(c->target >> (8 * i));
    }
    for (unsigned i = 0; i < 3; i++) {
        uint16_t v = (uint16_t)c->point[i];
        out[20 + 2 * i] = (unsigned char)v;
        out[21 + 2 * i] = (unsigned char)(v >> 8);
    }
}
static int hit_claim_decode(const unsigned char in[HIT_CLAIM_BYTES], hit_claim *c) {
    memset(c, 0, sizeof(*c));
    if (in[0] >> 4 != HIT_CLAIM_VERSION || ((in[0] & 15) != HIT_INCOMING && (in[0] & 15) != HIT_OUTGOING) ||
        in[1]) {
        return 0;
    }
    c->kind = in[0] & 15u;
    c->observe16 = (uint16_t)(in[2] | in[3] << 8);
    for (unsigned i = 0; i < 8; i++) {
        c->projectile |= (uint64_t)in[4 + i] << (8 * i);
        c->target |= (uint64_t)in[12 + i] << (8 * i);
    }
    for (unsigned i = 0; i < 3; i++) {
        c->point[i] = (int16_t)(uint16_t)(in[20 + 2 * i] | in[21 + 2 * i] << 8);
        if (c->point[i] == INT16_MIN) {
            return 0;
        }
    }
    return c->projectile && c->target;
}
static size_t hit_payload_encode(const hit_claim *claims, unsigned count, unsigned char *out,
                                 size_t capacity) {
    if (!count || count > HIT_CLAIMS_MAX || capacity < 1 + (size_t)count * HIT_CLAIM_BYTES) {
        return 0;
    }
    out[0] = (unsigned char)count;
    for (unsigned i = 0; i < count; i++) {
        hit_claim_encode(&claims[i], out + 1 + i * HIT_CLAIM_BYTES);
    }
    return 1 + (size_t)count * HIT_CLAIM_BYTES;
}
static int hit_payload_decode(const unsigned char *p, unsigned length, hit_claim *claims, unsigned *count) {
    if (length < 1 || !p[0] || p[0] > HIT_CLAIMS_MAX || length != 1 + (unsigned)p[0] * HIT_CLAIM_BYTES) {
        return 0;
    }
    for (unsigned i = 0; i < p[0]; i++) {
        if (!hit_claim_decode(p + 1 + i * HIT_CLAIM_BYTES, &claims[i])) {
            return 0;
        }
        for (unsigned j = 0; j < i; j++) {
            if (claims[j].projectile == claims[i].projectile) {
                return 0;
            }
        }
    }
    *count = p[0];
    return 1;
}
