/* Pick order, part: the kept C part's page (c_kept.h); it stays C's in both builds (included by
 * pick_order.h in the C build, by rust.h in the Rust build). */

static unsigned char *po_page; /* the stubs, near the targets */
