/* Pilot travel, kept C part (C in both builds: at its place at the end of rule.h, in the Rust build's
 * rust.h after the shell): the fifteen rules X4 calls through the trampolines, with X4's prototypes, and
 * their table; each calls the Rust rule by its C name. */

#define PTRV_RULE(n)                                                       \
    static uintptr_t ptrv_rule_##n(unsigned char *ship, double duration) { \
        return ptrv_rule(n, ship, duration);                               \
    }
PTRV_RULE(0)
PTRV_RULE(1)
PTRV_RULE(2)
PTRV_RULE(3)
PTRV_RULE(4)
PTRV_RULE(5)
PTRV_RULE(6)
PTRV_RULE(7)
PTRV_RULE(8)
PTRV_RULE(9)
PTRV_RULE(10)
#undef PTRV_RULE
#define PTRV_POST_RULE(n)                                                                    \
    static uintptr_t ptrv_rule_##n(unsigned char *source, unsigned char *event, double time, \
                                   unsigned char immediate) {                                \
        return ptrv_post_rule(n, source, event, time, immediate);                            \
    }
PTRV_POST_RULE(11)
PTRV_POST_RULE(12)
PTRV_POST_RULE(13)
PTRV_POST_RULE(14)
#undef PTRV_POST_RULE
static void *const ptrv_rules[PTRV_SITES] = {
        (void *)ptrv_rule_0,  (void *)ptrv_rule_1,  (void *)ptrv_rule_2,  (void *)ptrv_rule_3,
        (void *)ptrv_rule_4,  (void *)ptrv_rule_5,  (void *)ptrv_rule_6,  (void *)ptrv_rule_7,
        (void *)ptrv_rule_8,  (void *)ptrv_rule_9,  (void *)ptrv_rule_10, (void *)ptrv_rule_11,
        (void *)ptrv_rule_12, (void *)ptrv_rule_13, (void *)ptrv_rule_14};
