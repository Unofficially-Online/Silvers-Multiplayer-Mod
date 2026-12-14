static const thunk_unwind_recipe thunk_unwind_recipes[] = {
        {320, 15, 32, 20, {1, 15,   8, 0,    15, 0xf0, 13, 0xe0, 11, 0xd0,
                           9, 0xc0, 7, 0x70, 6,  0x60, 5,  0x30, 4,  0x50}},
        {576, 6, 48, 8, {1, 6, 2, 0, 6, 0x32, 2, 0x70}},
        {736, 5, 48, 8, {1, 5, 2, 0, 5, 0x60, 4, 0x30}},
        {2304, 6, 32, 8, {1, 6, 2, 0, 6, 0xb2, 2, 0x30}},
        {3456, 9, 48, 12, {1, 9, 3, 0, 9, 0x68, 2, 0, 4, 0x62, 0, 0}},
};

/* ---- Entries and registration ---- */

/* The function entries, as offsets in the page; static storage, since a registered table stays for good. */
static RUNTIME_FUNCTION thunk_unwind_functions[] = {
        {320, 348, 352}, {576, 595, 624}, {736, 754, 784}, {2304, 2323, 2336}, {3456, 3478, 3504},
};
#define THUNK_UNWIND_COUNT (sizeof(thunk_unwind_recipes) / sizeof(*thunk_unwind_recipes))
_Static_assert(sizeof(thunk_unwind_functions) / sizeof(*thunk_unwind_functions) == THUNK_UNWIND_COUNT,
               "unwind recipe/table count");
static DWORD64 thunk_unwind_bases[THUNK_UNWIND_COUNT];
static SRWLOCK thunk_unwind_lock = SRWLOCK_INIT;
typedef BOOLEAN(WINAPI *thunk_unwind_add_fn)(PRUNTIME_FUNCTION, DWORD, DWORD64);
