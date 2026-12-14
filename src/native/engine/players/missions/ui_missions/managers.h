/* UI missions, part: X4's mission and conversation managers, read only. */

/* ---- X4's mission and conversation managers, read only ---- */

/* The manager a global at rva points to, NULL when unreadable. */
static unsigned char *uimis_manager(unsigned rva) {
    unsigned char *m = NULL;
    return read_local(X4B(pnat_base, rva), &m, 8) ? m : NULL;
}
/* The number of entries of a vector at m + at, -1 when unreadable or not a whole number of entries. */
static long uimis_count(unsigned char *m, unsigned at, unsigned size) {
    uintptr_t b[2] = {0, 0};
    if (!m || !read_local(m + at, b, 16) || b[1] < b[0] || (b[1] - b[0]) % size) {
        return -1;
    }
    return (long)((b[1] - b[0]) / size);
}
/* The conversation manager's state and whether it holds a conversation; 0 when unreadable. */
static int uimis_conv_state(int *state, int *current) {
    unsigned char *m = uimis_manager(UIMIS_CONVERSATION_MANAGER);
    uintptr_t c = 0;
    *state = -1;
    *current = 0;
    if (!m || !read_local(m + UIMIS_CONV_STATE, state, 4) || !read_local(m + UIMIS_CONV_CURRENT, &c, 8)) {
        return 0;
    }
    *current = c != 0;
    return 1;
}
