/* Pilot foot slots, part: the pilot chair's pin table and X4's trigger table entries (C only;
 * Rust: pins_verify.rs). */

static const struct {
    unsigned rva, size;
    const char *sha;
} pchair_pin_table[] = {
        {0x9a1830u, 0x73,
         "48338cd62fa0b31ee523158af6e9a833d89f8386a25beffcf47ee0eb9fafc8d4"}, /* the event's constructor */
        {0x717458u, 0x141,
         "b6d39dcba76f0afeec52d49c90baf0fd790bb0bbac51b25afb7868a497d82bf6"}, /* 7173f0's chair config and its two posts */
        {0x716c2eu, 0xae,
         "68f6a7c3b9e41cfa89532a5fc0326119bc8d8a1ee7d3bd5cba5ae80be606dab4"}, /* 716670's lookup, tag and 7173f0 call */
        {0x5a3e40u, 0xc1,
         "079531847363ec3d42ed46b7ec0b643b5c0ec1e85cd32fc91757db62782a9c28"}, /* the character's properties */
        {0x3148d0u, 0x160,
         "c53271af00f390f1223e9b691f028e4cb3c425c0a8a4950c1599577f47adc1b8"}, /* a trigger's id by its name */
        {0x99a3f0u, 0x327,
         "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"}, /* PostEvent */
        {0x14b7140u, 0x160,
         "2f92bf1bda4f4f9e7bfa7bdd22e5f146ef38f9bca8caa7cabfba71a89939e38e"}, /* SMem::Allocate */
        {0x7142f2u, 0x1e,
         "0e2925f9907678878c9093facb03a839daa50bcc970970af4686331ab843a5dd"}, /* the game's start seat: instant 1 */
        {0x7055eau, 0x1a,
         "84c01e697b334e4393034f7160f74f5a749bfc07d8699ab3ef1ac6f6dc2ea1e0"}}; /* the teleport's seat: instant 0 */
/* The engine's trigger table (16-byte entries {name, id}): the three ids used here, by name. */
static const struct {
    unsigned entry, name;
    int id;
    const char *text;
} pchair_triggers[] = {{0x22b8680u, 0x2a10e08u, PCHAIR_ACTIVATE, "activate_chair"},
                       {0x22b8730u, 0x2a10f10u, PCHAIR_CONFIG_DEFAULT, "chairconfig_default"},
                       {0x22b8870u, 0x2a11078u, PCHAIR_DEACTIVATE, "deactivate_chair"}};
