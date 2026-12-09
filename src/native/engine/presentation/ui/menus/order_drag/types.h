/* Order drag, part: X4's addresses and offsets of the order location function, the stub's place on the
 * page and the function's type; it defines no variable and no function. */

/* ---- X4 facts ---- */

#define ODRAG_LOCATION 0x1083990u
#define ODRAG_LOCATION_SIZE 0x7c0u
#define ODRAG_LOCATION_SHA "3cdb1f307fbb7414b6a1b4d99554e897306251b47f653c72d684ea7b3d19024d"
#define ODRAG_SHIP_CLASS 0x70 /* GetOrderLocationData's test of the controllable (vtable +0x11e0) */
#define ODRAG_QUEUE 0x4b0u /* ...its orders: begin, end (+8) */
#define ODRAG_DEFAULT 0x4f8u /* ...its default order */
#define ODRAG_ORDER_ID 8u /* an order: what its script value holds */
#define ODRAG_VALUE_ORDER 0x11u /* that script value's type */
#define ODRAG_STUB 0x00u /* on this module's own near page */
#define ODRAG_TRAMPOLINE 0x20u
typedef unsigned char (*odrag_fn)(void *definition, void ***components, float *position, float *radius,
                                  unsigned char planned, const uint32_t *order);
