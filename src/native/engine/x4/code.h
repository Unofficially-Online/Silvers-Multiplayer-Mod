/* X4's code: where a code address lies, for stack walks. */

/* The 9.00 RVA of a code address (a return address) inside X4's image; ok 0 for an address outside it. */
static inline x4_u32 x4_code_rva(const void *address) {
    x4_u32 result = {0, 0};
    const unsigned char *p = address;
    if (p < image || p >= X4P(X4_RVA_IMAGE_END)) {
        return result;
    }
    result.ok = 1;
    result.value = (uint32_t)(X4R(p));
    return result;
}
