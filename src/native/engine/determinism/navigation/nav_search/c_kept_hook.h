/* Nav search, kept C part (the Rust build; RESHAPE CORE-REQUESTS "nav_search"): the watch's entry at the
 * search's entry stub. It hands navs_watch X4's eight arguments and its return address (the caller of the
 * search). */

static __attribute__((noinline)) float navs_hook(void *a, void *b, void *c, void *d, float radius, void *f,
                                                 unsigned char g, double limit) {
    return navs_watch(a, b, c, d, radius, f, g, limit, __builtin_return_address(0));
}
