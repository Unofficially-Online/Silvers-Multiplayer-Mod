/* The Execute slot of the MD start_conversation action and its manager's pending request vector. */
#define CVO_START_VTABLE 0x2c0dd78u
#define CVO_START_SLOT 3u
#define CVO_START_FN 0xbc6fc0u
#define CVO_START_QUEUE 0x1c0u
typedef uint64_t (*cvo_execute_fn)(void *, void *, void *);

static unsigned char *cvo_manager_native(void) {
    unsigned char *manager = NULL;
    return read_local(X4B(image, UIMIS_CONVERSATION_MANAGER), &manager, sizeof(manager)) ? manager : NULL;
}
static uintptr_t cvo_queue_end(const unsigned char *manager) {
    uintptr_t end = 0;
    if (manager) {
        memcpy(&end, manager + CVO_START_QUEUE + sizeof(end), sizeof(end));
    }
    return end;
}
static void **cvo_start_slot(const unsigned char *at) {
    return (void **)(X4B(at, CVO_START_VTABLE) + sizeof(void *) * CVO_START_SLOT);
}
static int cvo_start_pins(const unsigned char *at, uintptr_t base) {
    uintptr_t fn;
    memcpy(&fn, cvo_start_slot(at), sizeof(fn));
    return fn == X4B(base, CVO_START_FN);
}
