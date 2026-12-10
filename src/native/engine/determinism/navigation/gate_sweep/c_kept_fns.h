/* Gate sweep, kept C part (both builds; RESHAPE CORE-REQUESTS "gate_sweep"): X4's functions as the sweep
 * calls them (the thread's game time, the tick, IsClass, the gate's trigger disc by its macro). */

/* The trigger discs by the gate's macro (9.00 game data; radius: the mesh's inner vertices, half thickness: its z). */
static const struct {
    const char *macro;
    float radius, half;
} gsw_discs[] = {{"props_gates_orb_accelerator_01_macro", 1577.0f, 25.0f},
                 {"props_gates_orb_accelerator_02_macro", 1577.0f, 25.0f},
                 {"props_ter_accelerator_01_macro", 1577.0f, 25.0f},
                 {"props_gates_anc_gate_macro", 1761.0f, 26.28f},
                 {"props_gates_anc_gate_anim_macro", 1761.0f, 26.28f},
                 {"props_ter_gate_01_macro", 1761.0f, 26.28f}};
#define GSW_DISCS (sizeof(gsw_discs) / sizeof(*gsw_discs))
/* The thread's game time (TLS+0x300), NULL before X4 set the thread up (+0x10). */
static double *gsw_now_native(void) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    unsigned char *block = tls ? (unsigned char *)tls[0] : NULL;
    return block && block[0x10] ? (double *)(block + 0x300) : NULL;
}
static uint64_t gsw_tick_native(void) {
    return stats.issued;
}
static int gsw_is_class_native(void *component, int cls) {
    void **vtable = NULL;
    if (!component || !read_local(component, &vtable, 8) || !vtable) {
        return 0;
    }
    return ((unsigned char (*)(void *, int))vtable[573])(component, cls) != 0;
}
/* The gate's disc by its macro's id (the component's macro at +0x60, its id an MSVC std::string at +0x20). */
static int gsw_disc_native(void *gate, float *radius, float *half) {
    unsigned char *macro = NULL, s[0x20];
    uint64_t size = 0, capacity = 0, p = 0;
    char name[64];
    if (!gate || !read_local((unsigned char *)gate + 0x60, &macro, 8) || !macro ||
        !read_local(macro + 0x20, s, sizeof(s))) {
        return 0;
    }
    memcpy(&size, s + 0x10, 8);
    memcpy(&capacity, s + 0x18, 8);
    memcpy(&p, s, 8);
    if (!size || size >= sizeof(name) || capacity < size) {
        return 0;
    }
    if (capacity < 16) {
        memcpy(name, s, (size_t)size);
    } else if (!read_local((const void *)(uintptr_t)p, name, (size_t)size)) {
        return 0;
    }
    name[size] = 0;
    for (unsigned i = 0; i < GSW_DISCS; i++) {
        if (!strcmp(name, gsw_discs[i].macro)) {
            *radius = gsw_discs[i].radius;
            *half = gsw_discs[i].half;
            return 1;
        }
    }
    return 0;
}
