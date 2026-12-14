/* hash_ok (core/gate/pins.h): a pin over a module's own bytes passes once by hashing, then by its kept
 * copy (equal bytes, no hash); changed bytes, another length or another hash fail; the kept record sits in
 * its probe run from the address's own slot (the table C keeps, whichever language wrote it). The test
 * runs on an empty table: the passes earlier tests kept fill probe runs, and whether the run of this
 * address's slot was full (then nothing is kept) depends on where the program was loaded. */
static void test_pins(void) {
    static unsigned char bytes[64] = "abc";
    static hash_kept_t others[HASH_KEPT_SLOTS];
    const char *abc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    AcquireSRWLockExclusive(&hash_kept_lock);
    memcpy(others, hash_kept_table, sizeof(others));
    memset(hash_kept_table, 0, sizeof(hash_kept_table));
    const uint64_t others_bytes = hash_kept_bytes;
    hash_kept_bytes = 0;
    ReleaseSRWLockExclusive(&hash_kept_lock);
    const LONG64 hashed = hash_hashed, kept = hash_kept_hits, calls = hash_calls;
    const uint64_t total = hash_kept_bytes;
    assert(total + 3 <= HASH_KEPT_TOTAL);
    assert(hash_ok(bytes, 3, abc));
    assert(hash_hashed == hashed + 1 && hash_kept_hits == kept && hash_kept_bytes == total + 3);
    const uint64_t mix = ((uint64_t)(uintptr_t)bytes ^ ((uint64_t)3 << 48)) * 0x9e3779b97f4a7c15ULL;
    unsigned slot = (unsigned)(mix >> 52) & (HASH_KEPT_SLOTS - 1u), n = 0;
    for (; n < HASH_KEPT_PROBES && hash_kept_table[slot].data != bytes; n++) {
        assert(hash_kept_table[slot].bytes); /* a run has no hole before the record */
        slot = (slot + 1u) & (HASH_KEPT_SLOTS - 1u);
    }
    const hash_kept_t *e = &hash_kept_table[slot];
    assert(n < HASH_KEPT_PROBES && e->length == 3 && !strcmp(e->expected, abc));
    assert(!memcmp(e->bytes, "abc", 3) && e->bytes != bytes);
    assert(hash_ok(bytes, 3, abc)); /* kept: no hash */
    assert(hash_hashed == hashed + 1 && hash_kept_hits == kept + 1);
    bytes[1] = 'B';
    assert(!hash_ok(bytes, 3, abc)); /* changed bytes: hashed, and it fails */
    assert(hash_hashed == hashed + 2 && hash_kept_hits == kept + 1);
    bytes[1] = 'b';
    assert(!hash_ok(bytes, 2, abc)); /* another length at the same address */
    char other[65];
    memcpy(other, abc, 65);
    other[63] = 'e'; /* another hash of the same bytes */
    assert(!hash_ok(bytes, 3, other));
    assert(hash_hashed == hashed + 4 && hash_kept_hits == kept + 1 && hash_calls == calls + 5);
    assert(hash_ok(bytes, 3, abc) && hash_kept_hits == kept + 2 && hash_kept_bytes == total + 3);
    AcquireSRWLockExclusive(
            &hash_kept_lock); /* the earlier passes back (this test's 3-byte copy is let go) */
    memcpy(hash_kept_table, others, sizeof(others));
    hash_kept_bytes = others_bytes;
    ReleaseSRWLockExclusive(&hash_kept_lock);
    printf("x4 pins: hash_ok keeps a pass in its slot run; equal bytes pass unhashed; others fail PASS\n");
}
