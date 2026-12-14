/* X4's functions as the gate depends on them: a module names the functions it reads or patches in a needs
 * list, and x4_require checks that each still holds the bytes that were studied (its fingerprint). Installed
 * patch sites inside a function are read as X4's original bytes for the check. */

/* The gate's SHA-256 check (core/gate.c). */
static int hash_ok(const void *data, ULONG length, const char *expected);

/* 1 when every function of `needs` matches its fingerprint. `copy` is the caller's buffer, at least as large
 * as the largest needed function; a module keeps one static buffer, so repeated checks of unchanged code stay
 * cheap (the gate keeps the hashes of bytes it has seen at that buffer). A function with no pin (size 0) is
 * named, not checked. */
static int x4_require(const x4_function *const *needs, unsigned count, unsigned char *copy, size_t capacity) {
    for (unsigned i = 0; i < count; i++) {
        const x4_function *function = needs[i];
        if (!function->size) {
            continue;
        }
        if (function->size > capacity ||
            !x4_patch_read_original(image, function->rva, function->size, copy)) {
            return 0;
        }
        if (!hash_ok(copy, function->size, function->sha900)) {
            return 0;
        }
    }
    return 1;
}
