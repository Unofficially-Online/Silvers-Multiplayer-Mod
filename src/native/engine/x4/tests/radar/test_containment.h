/* The lean walk's class knowledge: three stand-in classes (slot 616 the shared 'yes' body, the 'no'
 * body, another one that answers from the object), and a stand-in CanContainObjects checker that
 * answers (slot 616's answer == its byte +0x40). */
static int test_rwalk_classes;
static unsigned test_rwalk_contain_asks;
static unsigned char test_rwalk_yes_fn(void) {
    return 1;
}
static unsigned char test_rwalk_no_fn(void) {
    return 0;
}
static unsigned char test_rwalk_other_fn(void) {
    return 0;
}
static void *test_rwalk_vt_yes[RWALK_CONTAIN_SLOT + 1u], *test_rwalk_vt_no[RWALK_CONTAIN_SLOT + 1u],
        *test_rwalk_vt_other[RWALK_CONTAIN_SLOT + 1u];
static unsigned char test_rwalk_contain(void *f, void *o) {
    ++test_rwalk_contain_asks;
    const void *const a = (*(void ***)o)[RWALK_CONTAIN_SLOT];
    const unsigned char answer = a == (void *)test_rwalk_yes_fn ? 1u
                                 : a == (void *)test_rwalk_no_fn
                                         ? 0u
                                         : (unsigned char)((((unsigned char *)o)[8] >> 2) & 1u);
    return answer == ((unsigned char *)f)[RWALK_CONTAIN_WANT];
}
