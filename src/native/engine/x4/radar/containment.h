/* slot 3 of the CanContainObjects checker: child slot 616 == the filter's +0x40 */
#define RWALK_CONTAIN_ASK 0xa47c60u
#define RWALK_CONTAIN_SLOT 616u        /* +0x1340 */
#define RWALK_CONTAIN_WANT 0x40u
#define RWALK_ANSWER_YES 0x9c980u      /* shared true answer */
#define RWALK_ANSWER_NO 0xb38c0u       /* shared false answer */
#define RWALK_CHUNK 16u
static const unsigned char rwalk_contain_ask_bytes[46] = {
        0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x48, 0x85, 0xd2, 0x74, 0x18, 0x48, 0x8b,
        0x02, 0x48, 0x8b, 0xca, 0xff, 0x90, 0x40, 0x13, 0x00, 0x00, 0x3a, 0x43, 0x40, 0x0f, 0x94, 0xc0,
        0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3, 0x32, 0xc0, 0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3};
static const unsigned char rwalk_answer_yes_bytes[3] = {0xb0, 0x01, 0xc3},
                           rwalk_answer_no_bytes[3] = {0x32, 0xc0, 0xc3};
/* The lean walk's knowledge of the descend filter: the two shared answers of slot 616 and what each
 * means for the walk. */
typedef struct {
    const void *yes, *no;
    unsigned char stop_yes, stop_no;
} rwalk_known;
static const void *rwalk_ask_test, *rwalk_yes_test,
        *rwalk_no_test;   /* tests only: in place of the three X4 functions */

/* The descend filter when it is X4's CanContainObjects checker asked after the accept filter: what
 * each shared answer of slot 616 makes it say. The checker answers (slot 616's al == its byte +0x40);
 * in 'after' mode a true answer keeps the walk out. */
static int rwalk_known_of(const rwalk_descend *descend, rwalk_known *k) {
    if (!descend || !descend->after || !descend->filter) {
        return 0;
    }
    const void *const ask = rwalk_ask_test      ? rwalk_ask_test
                            : rwalk_lean_pinned ? (const void *)X4P(RWALK_CONTAIN_ASK)
                                                : NULL;
    if (!ask || (*(void ***)descend->filter)[3] != ask) {
        return 0;
    }
    const unsigned char want = ((const unsigned char *)descend->filter)[RWALK_CONTAIN_WANT];
    k->yes = rwalk_yes_test ? rwalk_yes_test : (const void *)X4P(RWALK_ANSWER_YES);
    k->no = rwalk_no_test ? rwalk_no_test : (const void *)X4P(RWALK_ANSWER_NO);
    k->stop_yes = want == 1;
    k->stop_no = want == 0;
    return 1;
}
/* The lean walk's three X4 functions as they were read (no addresses inside them: the same bytes in
 * both builds). */
static int rwalk_lean_pins(void) {
    return !memcmp(X4P(RWALK_CONTAIN_ASK), rwalk_contain_ask_bytes, sizeof(rwalk_contain_ask_bytes)) &&
           !memcmp(X4P(RWALK_ANSWER_YES), rwalk_answer_yes_bytes, 3) &&
           !memcmp(X4P(RWALK_ANSWER_NO), rwalk_answer_no_bytes, 3);
}

#ifdef X4_RUST_BRIDGE
/* Addresses come from the current build only after matching the checker and its two pinned answers. */
static int rwalk_answers(rwalk_descend *descend, size_t *answers) {
    rwalk_known k;
    if (!rwalk_known_of(descend, &k)) {
        return 0;
    }
    answers[0] = (size_t)k.yes;
    answers[1] = (size_t)k.no;
    return 1 | (k.stop_yes << 1) | (k.stop_no << 2);
}
#endif
