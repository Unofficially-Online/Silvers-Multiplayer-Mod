/* Local audio, kept C part: the call pin reads X4's code bytes at a call site. It stays C with the pins
 * the module checks through C (RESHAPE CORE-REQUESTS.md, lane ui-b, local_audio); the C module includes it
 * at its old spot, the Rust module's shell at its end. */

/* 1 when the call that returns to ret calls target. */
static int laud_call_pin(uint32_t ret, uint32_t target) {
    const unsigned char *call = X4P(ret - 5u);
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    return call[0] == 0xe8 && rel == X4D(target, ret);
}
