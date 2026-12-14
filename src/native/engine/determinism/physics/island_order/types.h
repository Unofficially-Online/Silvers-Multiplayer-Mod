/* Island order: the constraint layout numbers, the stub page's size, the stop reason and the sort's type
 * the C body, its Rust twin and the tests share (determinism/physics/island_order.h). */

#define IORDER_STRIDE 0x360u
#define IORDER_ARRAY 0xa8u
#define IORDER_POINTS 4u
#define IORDER_POINT 0xc8u
#define IORDER_STUB_SIZE 0x1000u
#define IORDER_STOP_REASON 215u
typedef void (*iorder_sort_fn)(uint32_t *, uint32_t *, void *);
