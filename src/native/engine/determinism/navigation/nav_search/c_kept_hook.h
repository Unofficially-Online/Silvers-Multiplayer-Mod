/* Nav search, Rust build: the watch's entry is Rust's (x4::return_address_hook!, eight arguments; it hands
 * the watch X4's return address, the caller of the search). Its C name for the page's entry stub. */

float x4navs_navs_hook(void *a, void *b, void *c, void *d, float radius, void *f, unsigned char g,
                       double limit);
#define navs_hook x4navs_navs_hook
