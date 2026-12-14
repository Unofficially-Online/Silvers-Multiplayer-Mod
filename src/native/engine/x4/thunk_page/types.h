#define THUNK_PAGE_SIZE 4096u
#define THUNK_MAX_SLOT_SIZE 320u

static int thunk_slot_ready(unsigned offset);

typedef struct {
    DWORD state, protect;
    const void *allocation, *base;
    size_t size;
} thunk_page_info;
