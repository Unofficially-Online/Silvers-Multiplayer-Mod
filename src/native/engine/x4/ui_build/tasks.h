/* CancelConstruction names a task by its place in the container, across clients with different IDs. */
#define UIBUILD_TASKS 0xa68u
#define UIBUILD_TASK_LISTS 2u
#define UIBUILD_TASK_MAX 4096u
#define UIBUILD_TASK_STRIDE 0x18u

#ifndef X4MP_RUST_UI_BUILD
static int uibuild_task_list(unsigned char *container, unsigned list, uintptr_t *begin, uint32_t *count) {
    unsigned char *tasks = NULL;
    uintptr_t range[2];
    *begin = 0;
    *count = 0;
    if (!container || list >= UIBUILD_TASK_LISTS || !read_local(container + UIBUILD_TASKS, &tasks, 8)) {
        return 0;
    }
    if (!tasks) {
        return 1;
    }
    if (!read_local(tasks + list * UIBUILD_TASK_STRIDE, range, sizeof(range)) || range[1] < range[0] ||
        (range[1] - range[0]) % 8 || (range[1] - range[0]) / 8 > UIBUILD_TASK_MAX) {
        return 0;
    }
    *begin = range[0];
    *count = (uint32_t)((range[1] - range[0]) / 8);
    return 1;
}

static int uibuild_task_find(unsigned char *container, uint64_t id, unsigned *list, uint32_t *index) {
    for (unsigned l = 0; id && l < UIBUILD_TASK_LISTS; l++) {
        uintptr_t begin;
        uint32_t count;
        if (!uibuild_task_list(container, l, &begin, &count)) {
            return 0;
        }
        for (uint32_t i = 0; i < count; i++) {
            uint64_t value;
            if (read_local((const void *)(begin + 8u * i), &value, 8) && value == id) {
                *list = l;
                *index = i;
                return 1;
            }
        }
    }
    return 0;
}

static uint64_t uibuild_task_at(unsigned char *container, unsigned list, uint32_t index) {
    uintptr_t begin;
    uint32_t count;
    uint64_t value;
    return uibuild_task_list(container, list, &begin, &count) && index < count &&
                           read_local((const void *)(begin + 8u * index), &value, 8)
                   ? value
                   : 0;
}
#endif
