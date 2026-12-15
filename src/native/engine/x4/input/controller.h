/* Controller-active input, throttle and turn shaping on the two supported images.
 * Validate the reads, branch targets and writes before installing either entry.
 * The controller-active setter is used only by the input test. */
#define CTLS_ENTRY 0x122dbb0u
#define CTLS_CALLER 0x122b38fu        /* GameClient::Move's call of it (the only caller) */
#define CTLS_HEAD 5u                  /* mov [rsp+0x18],rbx */
#define CTLS_PIN_A 0x13u              /* entry .. the opcode of mov rax,[rip+d] (the input object) */
#define CTLS_PIN_B_AT 0x17u
#define CTLS_PIN_B 0x29u /* xor ebx,ebx .. the reads of the input object and GameClient +0x3d4 */
#define CTLS_CLAMP_AT 0x10cu /* maxss xmm0,[rip+d]: the bank's lower limit */
#define CTLS_STORE_AT 0x114u /* movss [rip+d],xmm0: the setpoint */
#define CTLS_SETPOINT 0x2f4b75cu /* the throttle setpoint (slot 1's bank outside a scope) */
#define CTLS_MIN 0x2f4b768u
#define CTLS_INPUT 0x6cf1560u /* X4's input object */
#define CTLS_ACTIVE 0x8fd0u /* its controller active byte */
/* (input, value): sets +0x8fd0 and tells its listeners (the map's), X4's own pad poll and mouse
 * update */
#define CTLS_SETTER 0xdd620u
#define CTLS_SETTER_SIZE 0x53u
#define CTLS_STUB 0x00u
#define CTLS_TRAMPOLINE 0x20u
#define CTLS_SHAPE 0xd94680u /* the request shaping (controller, &request, max, e) */
#define CTLS_SHAPE_PIN 0x2cu /* push rdi .. its test of +0x3d0 .. the sign call's opcode */
#define CTLS_SHAPE_HEAD 6u /* push rdi; sub rsp,0x40 */
#define CTLS_SHAPE_FLAG 0x3d0u /* PlayerController: this PC's controller active, as 0xd94700 copied it */
#define CTLS_EXPONENT 0x3d19b34u
#define CTLS_SHAPE_STUB 0x40u
#define CTLS_SHAPE_TRAMPOLINE 0x60u
static const unsigned ctls_shape_calls_at[3] = {
        0xd91e19u, 0xd91fbdu, 0xd9218du}; /* call 0xd94680 in 0xd91da0, 0xd91f40, 0xd92110 */
static const unsigned char ctls_shape_pin[CTLS_SHAPE_PIN] = {
        0x40, 0x57, 0x48, 0x83, 0xec, 0x40, 0x80, 0xb9, 0xd0, 0x03, 0x00, 0x00, 0x00, 0x48, 0x8b,
        0xfa, 0x0f, 0x29, 0x74, 0x24, 0x30, 0x0f, 0x28, 0xf2, 0x0f, 0x29, 0x7c, 0x24, 0x20, 0x0f,
        0x28, 0xfb, 0x74, 0x4e, 0xf3, 0x0f, 0x10, 0x02, 0x48, 0x89, 0x5c, 0x24, 0x50, 0xe8};
static const unsigned char ctls_pin_a[CTLS_PIN_A] = {0x48, 0x89, 0x5c, 0x24, 0x18, 0x55, 0x56,
                                                     0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83,
                                                     0xec, 0x40, 0x48, 0x8b, 0x05};
static const unsigned char ctls_pin_b[CTLS_PIN_B] = {
        0x33, 0xdb, 0x48, 0x8b, 0xf9, 0x44, 0x0f, 0xb6, 0xb8, 0x53, 0x90, 0x00, 0x00, 0x44,
        0x0f, 0xb6, 0xb0, 0xd0, 0x8f, 0x00, 0x00, 0x0f, 0xb6, 0xa8, 0xd1, 0x8f, 0x00, 0x00,
        0x8b, 0xb0, 0xd4, 0x8f, 0x00, 0x00, 0x8b, 0x81, 0xd4, 0x03, 0x00, 0x00, 0x90};
static const unsigned char ctls_clamp_op[4] = {0xf3, 0x0f, 0x5f, 0x05}; /* maxss xmm0,[rip+d] */
static const unsigned char ctls_store_op[4] = {0xf3, 0x0f, 0x11, 0x05}; /* movss [rip+d],xmm0 */
static const unsigned char ctls_setter_bytes[CTLS_SETTER_SIZE] = {
        0x40, 0x57, 0x48, 0x83, 0xec, 0x20, 0x0f, 0xb6, 0xfa, 0x38, 0x91, 0xd0, 0x8f, 0x00, 0x00, 0x74, 0x3c,
        0x48, 0x89, 0x5c, 0x24, 0x30, 0x88, 0x91, 0xd0, 0x8f, 0x00, 0x00, 0x48, 0x8b, 0x99, 0xb8, 0x8f, 0x00,
        0x00, 0x48, 0x89, 0x74, 0x24, 0x38, 0x48, 0x8b, 0xb1, 0xc0, 0x8f, 0x00, 0x00, 0x48, 0x3b, 0xde, 0x74,
        0x0f, 0x40, 0x0f, 0xb6, 0xcf, 0xff, 0x13, 0x48, 0x83, 0xc3, 0x08, 0x48, 0x3b, 0xde, 0x75, 0xf1, 0x48,
        0x8b, 0x5c, 0x24, 0x30, 0x48, 0x8b, 0x74, 0x24, 0x38, 0x48, 0x83, 0xc4, 0x20, 0x5f, 0xc3};
typedef void (*ctls_fn)(void *client);
typedef void (*ctls_shape_fn)(void *controller, float *request, float max, float exponent);
typedef void (*ctls_setter_fn)(void *input, unsigned char value);

static ctls_fn ctls_device_original(unsigned char *page) {
    return (ctls_fn)(void *)(page + CTLS_TRAMPOLINE);
}
static ctls_shape_fn ctls_shape_original(unsigned char *page) {
    return (ctls_shape_fn)(void *)(page + CTLS_SHAPE_TRAMPOLINE);
}
static int ctls_shape_active(const unsigned char *controller) {
    return controller && controller[CTLS_SHAPE_FLAG];
}
static int ctls_rel_reaches(unsigned at, unsigned length,
                            unsigned target) { /* the rel32 ending an instruction at `at` */
    int32_t rel = 0;
    memcpy(&rel, X4P(at + length - 4u), 4);
    return X4REL(at + length, rel) == target;
}
static int ctls_pins(void) {
    if (!image || memcmp(X4P(CTLS_ENTRY), ctls_pin_a, CTLS_PIN_A) ||
        memcmp(X4P(CTLS_ENTRY) + CTLS_PIN_B_AT, ctls_pin_b, CTLS_PIN_B)) {
        return 0;
    }
    if (memcmp(X4P(CTLS_ENTRY + CTLS_CLAMP_AT), ctls_clamp_op, 4) ||
        !ctls_rel_reaches(CTLS_ENTRY + CTLS_CLAMP_AT, 8, CTLS_MIN)) {
        return 0;
    }
    if (memcmp(X4P(CTLS_ENTRY + CTLS_STORE_AT), ctls_store_op, 4) ||
        !ctls_rel_reaches(CTLS_ENTRY + CTLS_STORE_AT, 8, CTLS_SETPOINT)) {
        return 0;
    }
    if (X4P(CTLS_CALLER)[0] != 0xe8 || !ctls_rel_reaches(CTLS_CALLER, 5, CTLS_ENTRY)) {
        return 0;
    }
    if (memcmp(X4P(CTLS_SHAPE), ctls_shape_pin, CTLS_SHAPE_PIN)) {
        return 0;
    }
    for (unsigned i = 0; i < 3;
         i++) { /* movss xmm3,[rip+d] (e) and the call, with mov rcx,rbx and cvtpd2ps between */
        const unsigned call = ctls_shape_calls_at[i];
        if (X4P(call)[0] != 0xe8 || !ctls_rel_reaches(call, 5, CTLS_SHAPE)) {
            return 0;
        }
        if (memcmp(X4P(call - 15u), "\xf3\x0f\x10\x1d", 4) ||
            !ctls_rel_reaches(call - 15u, 8, CTLS_EXPONENT)) {
            return 0;
        }
    }
    return 1;
}
static int ctls_setter_pin(void) {
    return image && !memcmp(X4P(CTLS_SETTER), ctls_setter_bytes, CTLS_SETTER_SIZE);
}
static unsigned char *ctls_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(CTLS_ENTRY)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(CTLS_ENTRY)),
                     e = (intptr_t)p - (intptr_t)(X4P(CTLS_SHAPE));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2 && e > INT32_MIN / 2 && e < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static void ctls_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}

static float *ctls_image_setpoint(void) {
    return (float *)(void *)X4P(CTLS_SETPOINT);
}
static int ctls_image_input(unsigned char **out) {
    return image && read_local(X4P(CTLS_INPUT), out, 8) && *out;
}
static int ctls_image_active(unsigned char *input, unsigned char *out) {
    return read_local(input + CTLS_ACTIVE, out, 1);
}
static void ctls_image_set(void *input, unsigned char value) {
    ((ctls_setter_fn)(void *)X4P(CTLS_SETTER))(input, value);
}
static int ctls_image_intact(int active, int shaped, const unsigned char *entry, const unsigned char *shape) {
    return (!active || !memcmp(X4P(CTLS_ENTRY), entry, 5)) && (!shaped || !memcmp(X4P(CTLS_SHAPE), shape, 5));
}
static int ctls_prepare_entries(unsigned char *ctls_page, unsigned char *ctls_patched,
                                unsigned char *ctls_shape_patched, ctls_fn entry, ctls_shape_fn shape) {
    DWORD old, ignored;
    if (!VirtualProtect(ctls_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(ctls_page, 0xcc, 0x1000);
    ctls_abs_jump(ctls_page + CTLS_STUB, (const void *)entry);
    memcpy(ctls_page + CTLS_TRAMPOLINE, ctls_pin_a, CTLS_HEAD);
    ctls_abs_jump(ctls_page + CTLS_TRAMPOLINE + CTLS_HEAD, X4P(CTLS_ENTRY) + CTLS_HEAD);
    ctls_abs_jump(ctls_page + CTLS_SHAPE_STUB, (const void *)shape);
    memcpy(ctls_page + CTLS_SHAPE_TRAMPOLINE, ctls_shape_pin, CTLS_SHAPE_HEAD);
    ctls_abs_jump(ctls_page + CTLS_SHAPE_TRAMPOLINE + CTLS_SHAPE_HEAD, X4P(CTLS_SHAPE) + CTLS_SHAPE_HEAD);
    if (!VirtualProtect(ctls_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), ctls_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)(ctls_page + CTLS_STUB) - (intptr_t)(X4P(CTLS_ENTRY) + 5));
    ctls_patched[0] = 0xe9;
    memcpy(ctls_patched + 1, &rel, 4);
    const int32_t shape_rel =
            (int32_t)((intptr_t)(ctls_page + CTLS_SHAPE_STUB) - (intptr_t)(X4P(CTLS_SHAPE) + 5));
    ctls_shape_patched[0] = 0xe9;
    memcpy(ctls_shape_patched + 1, &shape_rel, 4);

    return 1;
}
