/* Only the C emitter writes to the page. Its owner has not yet published the page. */
static void thunk_clear_page(unsigned char *page) {
    memset(page, 0, THUNK_PAGE_SIZE);
}

static void thunk_finish_page(unsigned char *page) {
#ifdef WORLD_WAIT_ENTRY
    world_wait_prepare_thunk(page);
#else
    (void)page;
#endif
}
