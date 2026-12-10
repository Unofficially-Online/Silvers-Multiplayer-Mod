/* Worker layout: the X4 numbers, limits and X4 function types the C module, its Rust twin and tests share.
 * Module: determinism/threads/worker_layout.h. */

/* ---- X4's code and data (9.00 addresses; the build table maps later builds) ---- */

#define WLAY_JTM X4_RVA_JOB_THREAD_MANAGER_INSTANCE              /* JobThreadManager* */
#define WLAY_JTM_WORKERS 0x528u          /* its worker count (unsigned) */
/* the two batch vectors {begin, end, capacity}, kind 0 then kind 1 */
#define WLAY_VECTORS X4_OFF_PATHING_MANAGER_BATCHES
/* AssignAgentToBatch's round-robin index, one per vector */
#define WLAY_NEXT X4_OFF_PATHING_MANAGER_BATCH_NEXT
#define WLAY_PENDING X4_OFF_PATHING_MANAGER_NEW_AGENTS /* the new-agent list: count, then its sentinel */
#define WLAY_BATCH 0x20u /* a batch's size: +0 kind byte, +8 count, +0x10 sentinel, +0x18 cursor */
#define WLAY_RESERVE 0xf1fad0u /* std::vector<Batch>::_Reallocate_exactly(vector, n) */
#define WLAY_BATCH_CTOR 0xf16920u /* a batch's list at element+8 (count, sentinel, cursor at the sentinel) */
#define WLAY_DESTROY 0xf28870u /* _Destroy_range(first, last) of batches */
#define WLAY_CTOR_BLOCK 0xeabb9eu /* the constructor's layout from the worker count */
#define WLAY_JOLT_SLOT 0x2a2aba8u /* XPhys::XJobSystem vtable 0x2a2aba0, slot 1 */
#define WLAY_JOLT_FN 0xc5940u /* GetMaxConcurrency: min([JTM+0x528], INT_MAX) */
#define WLAY_STOP_REASON 224u
#define WLAY_MIN 4u
#define WLAY_MAX 32u

/* X4's own functions for the batch vectors (the arm sets them; the tests set their own). */
typedef void (*wlay_reserve_fn)(void *vector, uint64_t n);
typedef void *(*wlay_ctor_fn)(void *list, void *element);
typedef void (*wlay_destroy_fn)(void *first, void *last);
