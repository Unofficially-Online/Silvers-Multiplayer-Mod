/* Compare the Execute slot against its pin in a writable test image and check the restore. */
static void tcvo_start_slot(unsigned char *region) {
    uintptr_t fn = (uintptr_t)X4B(region, CVO_START_FN);
    void **slot = cvo_start_slot(region);
    cvo_execute_fn original = cvo_start_original;
    memcpy(slot, &fn, sizeof(fn));
    assert(cvo_start_pins(region, (uintptr_t)region) && !cvo_start_installed && cvo_start_intact_at(region));
    assert(cvo_start_install_at(region) && cvo_start_installed && cvo_start_intact_at(region));
    assert(*slot == (void *)cvo_start_execute && (uintptr_t)cvo_start_original == fn);
    assert(!cvo_start_pins(region, (uintptr_t)region));
    *slot = (void *)tcvo_execute;
    assert(!cvo_start_intact_at(region));
    *slot = (void *)cvo_start_execute;
    cvo_md_pending = 2;
    cvo_start_restore_at(region);
    assert(!cvo_start_installed && !cvo_md_pending && cvo_start_pins(region, (uintptr_t)region));
    fn += 8;
    memcpy(slot, &fn, sizeof(fn));
    assert(!cvo_start_pins(region, (uintptr_t)region));
    cvo_start_original = original;
}
