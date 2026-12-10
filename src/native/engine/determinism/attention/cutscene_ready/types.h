/* Cutscene ready, part: the numbers and types tests and neighbours use (outside the Rust switch). */

#define CR_STOP_REASON 178u
#define CR_SITE 0x10d7a82u                /* jne after cmp byte [rdx+0x4ee],0 in the native post */
#define CR_ORIGINAL 0x850fu               /* 0f 85 */
#define CR_PATCHED 0xe990u                /* 90 e9: the same rel32 from the same next address */
#define CR_MANAGER X4_RVA_CUTSCENE_MANAGER_INSTANCE
#define CR_ACTIVE 0x30u /* manager: list of active cutscenes (node[0] next, node[2] cutscene) */
#define CR_FLAG X4_OFF_CUTSCENE_READY_POSTED
#define CR_KEY X4_OFF_CUTSCENE_KEY /* std::string, copied into the event */
#define CR_ID X4_OFF_CUTSCENE_ID
#define CR_EXTRA 0x68u
#define CR_EVENT_VTABLE X4_RVA_CUTSCENE_READY_EVENT_VTABLE /* U::CutsceneReadyEvent */
#define CR_ALLOCATE X4_RVA_MEMORY_ALLOCATE /* SMem::Allocate(size, -, -, -, alignment) */
#define CR_COPY 0xd2310u /* std::string copy construct (dst, src) */
/* EventSource::PostEventDeferred(source, event, time) */
#define CR_POST X4_RVA_EVENT_SOURCE_POST_EVENT_DEFERRED
#define CR_DELAY 2.0 /* X4's own fallback in 0x10d7a40 */

#define CR_TABLE 64u
#define CR_LIST_MAX 256u
typedef void *(*cr_alloc_fn)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned);
typedef void (*cr_copy_fn)(void *, const void *);
typedef void (*cr_post_fn)(void *, void *, double);
typedef struct {
    cr_alloc_fn alloc;
    cr_copy_fn copy;
    cr_post_fn post;
    int (*now)(double *);
} cr_fns;
typedef struct {
    unsigned char *cutscene;
    int id;
    double first;
    unsigned char seen, posted;
} cr_entry;
