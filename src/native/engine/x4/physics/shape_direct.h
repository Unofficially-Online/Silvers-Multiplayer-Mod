/* Checked call from the asset manager to its synchronous collision loader. */
#define SORDER_DIRECT 0x14ba980u
#define SORDER_DIRECT_CALL 0x14bad4cu

/* Queue callers keep their original loader. Only collision requests use this checked direct call. */
static sorder_direct_fn sorder_direct_target(void) {
    unsigned char call[5];
    int32_t rel;
    if (!read_local(X4P(SORDER_DIRECT_CALL), call, sizeof(call)) || call[0] != 0xe8) {
        return NULL;
    }
    memcpy(&rel, call + 1, 4);
    return X4REL(SORDER_DIRECT_CALL + 5u, rel) == SORDER_DIRECT ? (sorder_direct_fn)(void *)X4P(SORDER_DIRECT)
                                                                : NULL;
}
