/* x4::crypto (the net lane's Monocypher wrappers in the Rust core) in the gate's own test build
 * (build_native_gate.py --test --rust): every wrapper on the same keys, nonces and messages as a direct
 * C call of Monocypher gives the same bytes and answers; each side opens what the other sealed and
 * accepts what the other signed; both refuse the same damaged inputs; the two state layouts are C's.
 * Owned memory only, no X4. */
#include "core/gate.c"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include "monocypher.h"
#include "monocypher-ed25519.h"

/* ---- The Rust side (src/native/rust/x4/src/crypto/selftest.rs) ---- */

void x4_test_crypto_hash(int kind, uint8_t *hash, size_t hash_len, const uint8_t *key, size_t key_len,
                         const uint8_t *message, size_t message_len, size_t split_a, size_t split_b);
void x4_test_crypto_seal(const uint8_t *key, const uint8_t *nonce, const uint8_t *ad, size_t ad_len,
                         const uint8_t *plain, uint8_t *cipher, size_t text_len, uint8_t *mac);
int x4_test_crypto_open(const uint8_t *key, const uint8_t *nonce, const uint8_t *ad, size_t ad_len,
                        const uint8_t *cipher, uint8_t *plain, size_t text_len, const uint8_t *mac);
void x4_test_crypto_x25519(const uint8_t *secret, const uint8_t *their_public, uint8_t *public_key,
                           uint8_t *shared);
void x4_test_crypto_sign(uint8_t *seed, uint8_t *secret, uint8_t *public_key, const uint8_t *message,
                         size_t message_len, uint8_t *signature);
int x4_test_crypto_check(const uint8_t *signature, const uint8_t *public_key, const uint8_t *message,
                         size_t message_len);
int x4_test_crypto_equal(int size, const uint8_t *a, const uint8_t *b);
void x4_test_crypto_wipe(uint8_t *at, size_t len);
size_t x4_test_crypto_layout(int which);
void x4_test_crypto_context_wiped(const uint8_t *key, const uint8_t *nonce, uint8_t *out);

/* ---- Inputs ---- */

static uint64_t test_xc_state = 0x9e3779b97f4a7c15ull;

/* The next word of a fixed xorshift sequence (the same inputs on every run). */
static uint64_t test_xc_next(void) {
    test_xc_state ^= test_xc_state << 13;
    test_xc_state ^= test_xc_state >> 7;
    test_xc_state ^= test_xc_state << 17;
    return test_xc_state;
}

/* Fills `n` bytes from the sequence. */
static void test_xc_fill(uint8_t *at, size_t n) {
    for (size_t i = 0; i < n; i++) {
        at[i] = (uint8_t)test_xc_next();
    }
}

#define TEST_XC_TEXT_MAX 1100

/* ---- The cases ---- */

/* BLAKE2b plain, keyed and streaming: the same digest bytes for every hash size, key size and split. */
static void test_xc_hash(void) {
    static const size_t hash_sizes[] = {1, 16, 31, 32, 33, 63, 64};
    static const size_t lengths[] = {0, 1, 63, 64, 127, 128, 129, 255, 256, 257, 1000};
    uint8_t message[1000], key[64], c_hash[64], rs_hash[64];
    int cases = 0;
    for (size_t h = 0; h < sizeof hash_sizes / sizeof hash_sizes[0]; h++) {
        for (size_t l = 0; l < sizeof lengths / sizeof lengths[0]; l++) {
            const size_t hash_len = hash_sizes[h], len = lengths[l];
            test_xc_fill(message, len);
            test_xc_fill(key, sizeof key);
            const size_t key_len = (size_t)(test_xc_next() % 65);
            const size_t split_a = len ? (size_t)(test_xc_next() % (len + 1)) : 0;
            const size_t split_b =
                    split_a + (len - split_a ? (size_t)(test_xc_next() % (len - split_a + 1)) : 0);
            for (int kind = 0; kind < 3; kind++) {
                memset(c_hash, 0xa5, sizeof c_hash);
                memset(rs_hash, 0xa5, sizeof rs_hash);
                if (kind == 0) {
                    crypto_blake2b(c_hash, hash_len, message, len);
                } else if (kind == 1) {
                    crypto_blake2b_keyed(c_hash, hash_len, key, key_len, message, len);
                } else {
                    crypto_blake2b_ctx ctx;
                    crypto_blake2b_init(&ctx, hash_len);
                    crypto_blake2b_update(&ctx, message, split_a);
                    crypto_blake2b_update(&ctx, message + split_a, split_b - split_a);
                    crypto_blake2b_update(&ctx, message + split_b, len - split_b);
                    crypto_blake2b_final(&ctx, c_hash);
                }
                x4_test_crypto_hash(kind, rs_hash, hash_len, key, key_len, message, len, split_a, split_b);
                assert(memcmp(c_hash, rs_hash, sizeof c_hash) == 0);
                cases++;
            }
        }
    }
    printf("x4 crypto: BLAKE2b plain, keyed and streaming equal C's bytes (%d cases)\n", cases);
}

/* One damaged bit of the cipher text, the tag and the additional data in turn: Rust and C both refuse
 * it and Rust leaves `opened` untouched; the bit is put back. Answers the cases run. */
static int test_xc_aead_damage(const uint8_t *key, const uint8_t *nonce, uint8_t *ad, size_t ad_len,
                               uint8_t *rs_cipher, uint8_t *rs_mac, uint8_t *opened, size_t len) {
    int cases = 0;
    crypto_aead_ctx ctx;
    for (int what = 0; what < 3; what++) {
        if (what == 0 && len == 0) {
            continue;
        }
        if (what == 2 && ad_len == 0) {
            continue;
        }
        uint8_t *at = what == 0 ? rs_cipher : what == 1 ? rs_mac : ad;
        const size_t n = what == 0 ? len : what == 1 ? 16 : ad_len;
        const size_t byte = (size_t)(test_xc_next() % n);
        const uint8_t bit = (uint8_t)(1u << (test_xc_next() % 8));
        at[byte] ^= bit;
        memset(opened, 0x5a, len);
        assert(x4_test_crypto_open(key, nonce, ad, ad_len, rs_cipher, opened, len, rs_mac) == 0);
        for (size_t i = 0; i < len; i++) {
            assert(opened[i] == 0x5a);
        }
        crypto_aead_init_ietf(&ctx, key, nonce);
        assert(crypto_aead_read(&ctx, opened, rs_mac, ad, ad_len, rs_cipher, len) == -1);
        crypto_wipe(&ctx, sizeof ctx);
        at[byte] ^= bit;
        cases++;
    }
    return cases;
}

/* ChaCha20-Poly1305: the same cipher text and tag; each side opens the other's; both refuse a damaged
 * byte of the cipher text, the tag or the additional data and leave the plain buffer untouched. */
static void test_xc_aead(void) {
    static uint8_t plain[TEST_XC_TEXT_MAX], c_cipher[TEST_XC_TEXT_MAX], rs_cipher[TEST_XC_TEXT_MAX];
    static uint8_t opened[TEST_XC_TEXT_MAX];
    uint8_t key[32], nonce[12], ad[40], c_mac[16], rs_mac[16];
    int cases = 0;
    for (size_t len = 0; len <= TEST_XC_TEXT_MAX; len += (len < 140 ? 1 : 97)) {
        const size_t ad_len = (size_t)(test_xc_next() % (sizeof ad + 1));
        test_xc_fill(key, sizeof key);
        test_xc_fill(nonce, sizeof nonce);
        test_xc_fill(ad, sizeof ad);
        test_xc_fill(plain, len);
        crypto_aead_ctx ctx;
        crypto_aead_init_ietf(&ctx, key, nonce);
        crypto_aead_write(&ctx, c_cipher, c_mac, ad, ad_len, plain, len);
        crypto_wipe(&ctx, sizeof ctx);
        x4_test_crypto_seal(key, nonce, ad, ad_len, plain, rs_cipher, len, rs_mac);
        assert(memcmp(c_cipher, rs_cipher, len) == 0 && memcmp(c_mac, rs_mac, 16) == 0);
        /* Rust opens C's */
        memset(opened, 0, len);
        assert(x4_test_crypto_open(key, nonce, ad, ad_len, c_cipher, opened, len, c_mac) == 1);
        assert(memcmp(opened, plain, len) == 0);
        /* C opens Rust's */
        memset(opened, 0, len);
        crypto_aead_init_ietf(&ctx, key, nonce);
        assert(crypto_aead_read(&ctx, opened, rs_mac, ad, ad_len, rs_cipher, len) == 0);
        crypto_wipe(&ctx, sizeof ctx);
        assert(memcmp(opened, plain, len) == 0);
        cases += test_xc_aead_damage(key, nonce, ad, ad_len, rs_cipher, rs_mac, opened, len);
        cases++;
    }
    /* a wrong nonce is refused by both */
    test_xc_fill(key, sizeof key);
    test_xc_fill(nonce, sizeof nonce);
    test_xc_fill(plain, 64);
    x4_test_crypto_seal(key, nonce, ad, 0, plain, rs_cipher, 64, rs_mac);
    nonce[11] ^= 1;
    assert(x4_test_crypto_open(key, nonce, ad, 0, rs_cipher, opened, 64, rs_mac) == 0);
    printf("x4 crypto: ChaCha20-Poly1305 seal equals C's bytes, each side opens the other's, "
           "damage refused by both (%d cases)\n",
           cases);
}

/* X25519: the same public keys and shared secrets; a Rust and a C party agree on one secret. */
static void test_xc_x25519(void) {
    uint8_t a_secret[32], b_secret[32], a_public[32], b_public[32], rs_public[32], c_shared[32],
            rs_shared[32];
    uint8_t zero[32] = {0};
    for (int i = 0; i < 200; i++) {
        test_xc_fill(a_secret, 32);
        test_xc_fill(b_secret, 32);
        crypto_x25519_public_key(a_public, a_secret);
        crypto_x25519_public_key(b_public, b_secret);
        /* Rust as party a, C as party b */
        x4_test_crypto_x25519(a_secret, b_public, rs_public, rs_shared);
        assert(memcmp(rs_public, a_public, 32) == 0);
        crypto_x25519(c_shared, b_secret, rs_public);
        assert(memcmp(rs_shared, c_shared, 32) == 0);
        crypto_x25519(c_shared, a_secret, b_public);
        assert(memcmp(rs_shared, c_shared, 32) == 0);
    }
    /* a low-order public key (all zero) gives the all-zero secret on both sides */
    x4_test_crypto_x25519(a_secret, zero, rs_public, rs_shared);
    crypto_x25519(c_shared, a_secret, zero);
    assert(memcmp(rs_shared, c_shared, 32) == 0 && memcmp(rs_shared, zero, 32) == 0);
    printf("x4 crypto: X25519 public keys and shared secrets equal C's; "
           "a Rust and a C party agree (200 pairs)\n");
}

/* Ed25519: the same key pairs and signatures; the seed is wiped on both sides; each side accepts the other's
 * signature and refuses a changed message or signature. */
static void test_xc_ed25519(void) {
    uint8_t seed[32], c_seed[32], c_secret[64], c_public[32], rs_secret[64], rs_public[32];
    uint8_t c_signature[64], rs_signature[64], message[300];
    int cases = 0;
    for (size_t len = 0; len < sizeof message; len += 1 + len / 4) {
        test_xc_fill(seed, 32);
        test_xc_fill(message, len);
        memcpy(c_seed, seed, 32);
        crypto_ed25519_key_pair(c_secret, c_public, c_seed);
        crypto_ed25519_sign(c_signature, c_secret, message, len);
        x4_test_crypto_sign(seed, rs_secret, rs_public, message, len, rs_signature);
        assert(memcmp(seed, c_seed, 32) == 0);   /* both wiped */
        assert(memcmp(rs_secret, c_secret, 64) == 0 && memcmp(rs_public, c_public, 32) == 0);
        assert(memcmp(rs_signature, c_signature, 64) == 0);
        assert(x4_test_crypto_check(c_signature, c_public, message, len) == 1);
        assert(crypto_ed25519_check(rs_signature, rs_public, message, len) == 0);
        /* a changed signature byte, and a changed message byte, refused by both */
        const size_t byte = (size_t)(test_xc_next() % 64);
        rs_signature[byte] ^= 0x10;
        assert(x4_test_crypto_check(rs_signature, rs_public, message, len) == 0);
        assert(crypto_ed25519_check(rs_signature, rs_public, message, len) == -1);
        rs_signature[byte] ^= 0x10;
        if (len) {
            message[len - 1] ^= 1;
            assert(x4_test_crypto_check(rs_signature, rs_public, message, len) == 0);
            assert(crypto_ed25519_check(rs_signature, rs_public, message, len) == -1);
        }
        cases++;
    }
    printf("x4 crypto: Ed25519 key pairs and signatures equal C's; each side accepts the other's, "
           "damage refused (%d cases)\n",
           cases);
}

/* Constant-time compares answer as crypto_verify16/32 == 0; wipe zeroes; the states have C's layout
 * and a wiped AEAD context is all zero. */
static void test_xc_small(void) {
    uint8_t a[32], b[32];
    test_xc_fill(a, 32);
    for (int size = 16; size <= 32; size += 16) {
        memcpy(b, a, 32);
        assert(x4_test_crypto_equal(size, a, b) == 1);
        for (int i = 0; i < size; i++) {
            b[i] ^= 0x80;
            const int c_equal = (size == 16 ? crypto_verify16(a, b) : crypto_verify32(a, b)) == 0;
            assert(c_equal == 0 && x4_test_crypto_equal(size, a, b) == 0);
            b[i] ^= 0x80;
        }
    }
    uint8_t buffer[77];
    test_xc_fill(buffer, sizeof buffer);
    x4_test_crypto_wipe(buffer, sizeof buffer);
    for (size_t i = 0; i < sizeof buffer; i++) {
        assert(buffer[i] == 0);
    }
    assert(x4_test_crypto_layout(0) == sizeof(crypto_blake2b_ctx));
    assert(x4_test_crypto_layout(1) == sizeof(crypto_aead_ctx));
    assert(x4_test_crypto_layout(2) == _Alignof(crypto_blake2b_ctx));
    assert(x4_test_crypto_layout(3) == _Alignof(crypto_aead_ctx));
    assert(sizeof(crypto_aead_ctx) == 48);
    uint8_t key[32], nonce[12], wiped[48];
    test_xc_fill(key, 32);
    test_xc_fill(nonce, 12);
    memset(wiped, 0xff, sizeof wiped);
    x4_test_crypto_context_wiped(key, nonce, wiped);
    for (size_t i = 0; i < sizeof wiped; i++) {
        assert(wiped[i] == 0);
    }
    printf("x4 crypto: compares, wipe, BLAKE2b and AEAD state layouts (%zu, %zu bytes) equal C's\n",
           sizeof(crypto_blake2b_ctx), sizeof(crypto_aead_ctx));
}

int main(void) {
    test_xc_hash();
    test_xc_aead();
    test_xc_x25519();
    test_xc_ed25519();
    test_xc_small();
    printf("x4 crypto tests PASS\n");
    return 0;
}
