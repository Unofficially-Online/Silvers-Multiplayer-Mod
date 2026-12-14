static void unwind_drop_locked(unwind_entry_t *e) {
    if (e->added) {
        RtlDeleteFunctionTable(&e->fn);
        e->added = 0;
        unwind_fast_new_epoch();
    }
}
