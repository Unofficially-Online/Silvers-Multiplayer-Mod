/* Gate, part: pins: X4's original bytes for every module's pin (hash_ok, the kept passes), gate.sha256's
 * digest (digest_hex). */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (pins_check) */
/* While a module's code patch is in place, reads through hash_ok, read_local and sample_read see X4's
 * original bytes, so other modules' pins keep passing in either arming order. Defined after the modules. */
static int fp_patch_overlaps(const void *source, size_t bytes);
static void fp_patch_view(const void *source, void *copy, size_t bytes);
static unsigned hash_kept_slot(const void *data, ULONG length) {
    const uint64_t x = ((uint64_t)(uintptr_t)data ^ ((uint64_t)length << 48)) * 0x9e3779b97f4a7c15ULL;
    return (unsigned)(x >> 52) & (HASH_KEPT_SLOTS - 1u);
}
/* 1: bytes [data, data+length) equal a kept copy that hashed to expected. */
static int hash_kept_match(const void *where, const void *bytes, ULONG length, const char *expected) {
    int ok = 0;
    AcquireSRWLockShared(&hash_kept_lock);
    for (unsigned n = 0, h = hash_kept_slot(where, length); n < HASH_KEPT_PROBES;
         n++, h = (h + 1u) & (HASH_KEPT_SLOTS - 1u)) {
        const hash_kept_t *e = &hash_kept_table[h];
        if (!e->bytes) {
            break;
        }
        if (e->data == where && e->length == length && !strcmp(e->expected, expected)) {
            ok = !memcmp(e->bytes, bytes, length);
            break;
        }
    }
    ReleaseSRWLockShared(&hash_kept_lock);
    return ok;
}
static void hash_kept_add(const void *where, const void *bytes, ULONG length, const char *expected) {
    if (!length || length > HASH_KEPT_BYTES || strlen(expected) != 64) {
        return;
    }
    unsigned char *copy = malloc(length);
    if (!copy) {
        return;
    }
    memcpy(copy, bytes, length);
    AcquireSRWLockExclusive(&hash_kept_lock);
    for (unsigned n = 0, h = hash_kept_slot(where, length); n < HASH_KEPT_PROBES;
         n++, h = (h + 1u) & (HASH_KEPT_SLOTS - 1u)) {
        hash_kept_t *e = &hash_kept_table[h];
        if (e->bytes && e->data == where && e->length == length && !strcmp(e->expected, expected)) {
            break; /* kept already */
        }
        if (e->bytes) {
            continue;
        }
        if (hash_kept_bytes + length > HASH_KEPT_TOTAL) {
            break;
        }
        e->data = where;
        e->length = length;
        memcpy(e->expected, expected, 65);
        e->bytes = copy;
        copy = NULL;
        hash_kept_bytes += length;
        break;
    }
    ReleaseSRWLockExclusive(&hash_kept_lock);
    if (copy) {
        free(copy);
        InterlockedIncrement64(&hash_kept_full);
    }
}
static int hash_ok(const void *data, ULONG length, const char *expected) {
    BCRYPT_ALG_HANDLE a = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    unsigned char raw[32];
    char hex[65];
    int ok = 0;
    unsigned char *view = NULL;
    const void *where = data;
    InterlockedIncrement64(&hash_calls);
    /* A pin inside the image: the running build's hash of it (x4/builds.h; the 9.00 hash on 9.00). */
    if (x4_build && image && (const unsigned char *)data >= image &&
        (const unsigned char *)data < image + x4_builds[x4_build].image_size) {
        expected = x4_pin_sha((size_t)((const unsigned char *)data - image), length, expected);
    } else if (x4_build) { /* a module's own copy of image bytes */
        expected = x4_pin_sha_copy(length, expected);
    }
    if (fp_patch_overlaps(data, length)) {
        if (!(view = malloc(length))) {
            return 0;
        }
        memcpy(view, data, length);
        fp_patch_view(data, view, length);
        data = view;
    }
    if (expected && hash_kept_match(where, data, length, expected)) {
        InterlockedIncrement64(&hash_kept_hits);
        free(view);
        return 1;
    }
    InterlockedIncrement64(&hash_hashed);
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) {
        goto done;
    }
    if (BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0) < 0) {
        goto done;
    }
    if (BCryptHashData(h, (PUCHAR)data, length, 0) < 0 || BCryptFinishHash(h, raw, 32, 0) < 0) {
        goto done;
    }
    hex32(raw, hex);
    ok = strcmp(hex, expected) == 0;
    if (ok) {
        hash_kept_add(where, data, length, expected);
    }
done:
    if (h) {
        BCryptDestroyHash(h);
    }
    if (a) {
        BCryptCloseAlgorithmProvider(a, 0);
    }
    free(view);
    return ok;
}
/* ---- The declared state's digest ---- */

/* gate.sha256: the probe's per-tick digest, as X4LAN_SHA256.digest, without pure Lua's cost.
 * UI thread only; the algorithm handle stays open for the process. */
static int digest_hex(const void *data, size_t length, char out[65]) {
    BCRYPT_HASH_HANDLE h = NULL;
    unsigned char raw[32];
    int ok = 0;
    if (length > 0xffffffffu) {
        return 0;
    }
    if (!digest_alg && BCryptOpenAlgorithmProvider(&digest_alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) {
        digest_alg = NULL;
        return 0;
    }
    if (BCryptCreateHash(digest_alg, &h, NULL, 0, NULL, 0, 0) >= 0 &&
        BCryptHashData(h, (PUCHAR)data, (ULONG)length, 0) >= 0 && BCryptFinishHash(h, raw, 32, 0) >= 0) {
        hex32(raw, out);
        ok = 1;
    }
    if (h) {
        BCryptDestroyHash(h);
    }
    return ok;
}
#endif
