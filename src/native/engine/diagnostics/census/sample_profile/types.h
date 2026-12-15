/* Module records and Windows function types shared by the sampler and its native tests. */
/* A loaded module and its function table. */
typedef struct {
    uintptr_t base, end;
    const RUNTIME_FUNCTION *table;
    DWORD count;
} sprof_module;
/* An X4 function counted by name: samples with it on the stack, and those inside a step. */
typedef struct {
    uint32_t rva;
    const char *label;
    uint64_t count, step;
} sprof_mark;

/* A counted key. */
typedef struct {
    uint32_t key;
    uint64_t count, step;
} sprof_count;

/* NtQueryInformationThread's ThreadBasicInformation. */
typedef struct {
    LONG exit_status;
    PVOID teb;
    PVOID process, thread;
    ULONG_PTR affinity;
    LONG priority, base_priority;
} sprof_thread_info;
typedef LONG(NTAPI *sprof_query_fn)(HANDLE, int, PVOID, ULONG, PULONG);
typedef BOOL(WINAPI *sprof_enum_fn)(HANDLE, HMODULE *, DWORD, LPDWORD);
