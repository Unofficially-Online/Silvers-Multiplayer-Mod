/* Loadout order, part: the kept C part's page (c_kept.h) and the thread-local the tests set; they stay C's in
 * both builds (included by loadout_order.h in the C build, by rust.h in the Rust build). */

static unsigned char *ll_page;
static _Thread_local const void *ll_current; /* the container the generator on this thread works for */
