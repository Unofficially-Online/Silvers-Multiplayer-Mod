/* Userdata view part, kept C: the three UI exports' entries in X4's export table, our page of jumps above the
 * image, the arming that writes both, and the per-tick check of the entries. Included by session/userdata.h
 * and (Rust build) session/userdata/c_kept.h. */

static unsigned char *udv_page;
static uint32_t *udv_entries[UDV_EXPORTS], udv_original[UDV_EXPORTS];
static const char *const udv_names[UDV_EXPORTS] = {"GetUserData", "GetUserDataSigned", "SetUserData"};
static const uint32_t udv_rvas[UDV_EXPORTS] = {UDV_EXPORT_GET, UDV_EXPORT_GET_SIGNED, UDV_EXPORT_SET};
/* An export table entry holds the running build's RVA (the loader's), not a 9.00 one: the stub's offset from the image. */
static uint32_t udv_stub_rva(unsigned i) {
    const unsigned char *stub = udv_page + i * UDV_STUB;
    return (uint32_t)(stub - image);
}
static unsigned char *udv_alloc_page(unsigned char *base, size_t size) {
    uintptr_t start = ((uintptr_t)base + size + 0xffffu) & ~(uintptr_t)0xffff;
    for (uintptr_t at = start; at + 0x1000u - (uintptr_t)base < 0xffff0000u; at += 0x10000u) {
        unsigned char *p = VirtualAlloc((void *)at, 0x1000u, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (p) {
            return p;
        }
    }
    return NULL;
}
static void udv_unpatch(void) {
    for (unsigned i = 0; i < UDV_EXPORTS; i++) {
        if (udv_entries[i] && *udv_entries[i] == udv_stub_rva(i)) {
            ux_set_entry(udv_entries[i], udv_original[i]);
        }
    }
    udv_installed = 0;
}
/* The entries of the three exports in base's export table, each holding the build's RVA of its export. */
static int udv_find_entries(unsigned char *base, size_t size) {
    uint32_t *functions, *names, count, nfunctions;
    uint16_t *ordinals;
    if (!ux_directory(base, size, &functions, &names, &ordinals, &count, &nfunctions)) {
        return 0;
    }
    for (unsigned j = 0; j < UDV_EXPORTS; j++) {
        udv_entries[j] = NULL;
    }
    for (uint32_t i = 0; i < count; i++) {
        if (names[i] >= size || ordinals[i] >= nfunctions) {
            return 0;
        }
        const char *name = (const char *)base + names[i];
        for (unsigned j = 0; j < UDV_EXPORTS; j++) {
            if (!strcmp(name, udv_names[j])) {
                udv_entries[j] = &functions[ordinals[i]];
                udv_original[j] = functions[ordinals[i]];
            }
        }
    }
    for (unsigned j = 0; j < UDV_EXPORTS; j++) {
        if (!udv_entries[j] || udv_original[j] != (uint32_t)(X4B(base, udv_rvas[j]) - base)) {
            return 0;
        }
    }
    return 1;
}

/* ---- Arm, check, restore ---- */

/* Pins and export entries checked, both documents moved into the shadow, then the entries swapped;
 * 0 and udv_why. */
static int udv_arm(void) {
    if (udv_armed) {
        return 1;
    }
    if (!image || !stats.active) {
        udv_why = "not_started";
        return 0;
    }
    if (stats.issued || boot_phase || GetCurrentThreadId() != ui_thread) {
        udv_why = "late_or_thread";
        return 0;
    }
    if (!udv_pins()) {
        udv_why = "pins";
        return 0;
    }
    if (!udv_find_entries(image, 0x6fa9000u)) {
        udv_why = "exports";
        return 0;
    }
    if (!udv_document(UDV_DOC_A)) {
        udv_why = "profile";
        return 0;
    }
    if (!udv_doc_set) {
        udv_doc_set = (udv_doc_set_fn)(void *)X4P(UDV_SET);
    }
    if (!udv_doc_remove) {
        udv_doc_remove = (udv_doc_remove_fn)(void *)X4P(UDV_REMOVE);
    }
    udv_get_orig = (udv_get_fn)(void *)X4P(UDV_EXPORT_GET);
    udv_get_signed_orig = (udv_get_fn)(void *)X4P(UDV_EXPORT_GET_SIGNED);
    udv_set_orig = (udv_set_export_fn)(void *)X4P(UDV_EXPORT_SET);
    if (!udv_page) {
        udv_page = udv_alloc_page(image, 0x6fa9000u);
    }
    DWORD old;
    if (!udv_page || !VirtualProtect(udv_page, 0x1000u, PAGE_READWRITE, &old)) {
        udv_why = "page";
        return 0;
    }
    void *targets[UDV_EXPORTS] = {(void *)udv_get_user_data, (void *)udv_get_user_data_signed,
                                  (void *)udv_set_user_data};
    memset(udv_page, 0xcc, 0x1000u);
    for (unsigned i = 0; i < UDV_EXPORTS; i++) { /* jmp qword [rip+0]; dq target */
        unsigned char *s = udv_page + i * UDV_STUB;
        s[0] = 0xff;
        s[1] = 0x25;
        memset(s + 2, 0, 4);
        memcpy(s + 6, &targets[i], 8);
    }
    if (!VirtualProtect(udv_page, 0x1000u, PAGE_EXECUTE_READ, &old)) {
        udv_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), udv_page, 0x1000u);
    udv_shadow_clear();
    udv_moved = 0;
    udv_move_document(udv_document(UDV_DOC_A));
    udv_move_document(udv_document(UDV_DOC_B));
    for (unsigned i = 0; i < UDV_EXPORTS; i++) {
        if (!ux_set_entry(udv_entries[i], udv_stub_rva(i))) {
            udv_installed = 1;
            udv_unpatch();
            udv_why = "patch";
            return 0;
        }
    }
    udv_installed = 1;
    udv_armed = 1;
    udv_why = "armed";
    return 1;
}
static int udv_check(void) {
    if (!udv_installed) {
        return 1;
    }
    for (unsigned i = 0; i < UDV_EXPORTS; i++) {
        if (*udv_entries[i] != udv_stub_rva(i)) {
            udv_why = "entry_changed";
            return 0;
        }
    }
    return 1;
}
