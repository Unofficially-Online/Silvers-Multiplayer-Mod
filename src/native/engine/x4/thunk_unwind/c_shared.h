static const thunk_unwind_recipe thunk_unwind_recipes[] = {
        {320, 15, 32, 20, {1, 15,   8, 0,    15, 0xf0, 13, 0xe0, 11, 0xd0,
                           9, 0xc0, 7, 0x70, 6,  0x60, 5,  0x30, 4,  0x50}},
        {576, 6, 48, 8, {1, 6, 2, 0, 6, 0x32, 2, 0x70}},
};

/* ---- Entries and registration ---- */

/* The function entries, as offsets in the page; static storage, since a registered table stays for good. */
static RUNTIME_FUNCTION thunk_unwind_functions[] = {
        {320, 348, 352},
        {576, 595, 624},
};
#define THUNK_UNWIND_COUNT (sizeof(thunk_unwind_recipes) / sizeof(*thunk_unwind_recipes))
_Static_assert(sizeof(thunk_unwind_functions) / sizeof(*thunk_unwind_functions) == THUNK_UNWIND_COUNT,
               "unwind recipe/table count");
static DWORD64 thunk_unwind_bases[THUNK_UNWIND_COUNT];
static SRWLOCK thunk_unwind_lock = SRWLOCK_INIT;
typedef BOOLEAN(WINAPI *thunk_unwind_add_fn)(PRUNTIME_FUNCTION, DWORD, DWORD64);
