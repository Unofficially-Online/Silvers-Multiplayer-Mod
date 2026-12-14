static unwind_entry_t *unwind_stub_add(const char *name, const unsigned char *begin, unsigned size,
                                       uint32_t site, const unwind_op_t *ops, unsigned count) {
    return unwind_stub_add_in(image, name, begin, size, site, ops, count);
}
/* Before a stub page is freed (tests): its entries go. */
__attribute__((unused)) static void unwind_page_free(const unsigned char *page, size_t size) {
    AcquireSRWLockExclusive(&unwind_lock);
    for (LONG i = 0; i < unwind_entry_count; i++) {
        unwind_entry_t *x = &unwind_entries[i];
        if (x->added && x->begin >= page && x->begin < page + size) {
            unwind_drop_locked(x);
        }
    }
    ReleaseSRWLockExclusive(&unwind_lock);
}
