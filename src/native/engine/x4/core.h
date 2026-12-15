/* X4 library core: the shapes of X4 facts, read results, and the reads every getter is built on.
 * The facts themselves are generated (generated/facts.h); this file is what they are made of.
 * Only x4/ reads X4 memory. */
#pragma once

static int read_local(const void *, void *, size_t); /* the gate's guarded read (lockstep_gate.c) */

/* ---- Fact types ---- */

/* An X4 function a module depends on: its 9.00 RVA, the pinned length (0: not pinned), the SHA-256 of the
 * pinned 9.00 bytes (64 hex digits) and the fact's name for logs. Rust's x4::facts::Function has the same
 * layout. */
typedef struct {
    uint32_t rva, size;
    const char *sha900, *name;
} x4_function;

/* What X4 has at a site (docs/NATIVE-SOURCE-LAYOUT.md 5b): the patch-site object aims and checks by it. */
enum {
    X4_SITE_OTHER,
    X4_SITE_LOAD, /* mov r64,[rip+d32] of the global target */
    X4_SITE_CALL, /* call rel32 of the function target */
    X4_SITE_CALL_THROUGH, /* call [reg+disp] through a vtable slot: the 6 bytes are the original */
    X4_SITE_JUMP, /* jmp rel32 to target */
    X4_SITE_ENTRY, /* a function's first word */
    X4_SITE_SLOT, /* a vtable or data pointer to target */
    X4_SITE_DATA, /* a data word */
    X4_SITE_BRANCH, /* a conditional jump, flipped or cut */
    /* an instruction with a rip-relative operand to target: modrm = its displacement's offset */
    X4_SITE_RIP_REF
};

/* An instruction of X4's that a module patches or checks: its 9.00 RVA, its original bytes (length 0: not
 * compared), the pinned function that holds it (NULL: none), the 9.00 RVA it loads or calls (0: none), its
 * kind and a load's ModRM byte (the register it loads). */
typedef struct {
    uint32_t rva, length;
    const unsigned char *original;
    const x4_function *within;
    uint32_t target;
    uint8_t kind, modrm;
} x4_site;

/* A load mov r64,[rip+d32]: the instruction's 9.00 RVA and its ModRM byte (the register it loads). */
typedef struct {
    uint32_t rva;
    uint8_t modrm;
} x4_rip_load;

/* A byte range of an X4 object: its offset and its length (a facts table's row). */
typedef struct {
    uint32_t offset, size;
} x4_byte_range;

/* A byte range whose 16-byte groups each hold an x, y, z vector when vectors is 1 (a facts table's row). */
typedef struct {
    uint32_t offset, size;
    uint8_t vectors;
} x4_lane_range;

/* ---- Read results ---- */

/* A scalar read: ok is 0 when the object could not be read (X4 objects can die under us). */
typedef struct {
    int ok;
    uint8_t value;
} x4_u8;
typedef struct {
    int ok;
    int32_t value;
} x4_i32;
typedef struct {
    int ok;
    uint32_t value;
} x4_u32;
typedef struct {
    int ok;
    uint64_t value;
} x4_u64;
typedef struct {
    int ok;
    int value;
} x4_bool;
typedef struct {
    int ok;
    int8_t value;
} x4_i8;
typedef struct {
    int ok;
    uint16_t value;
} x4_u16;
typedef struct {
    int ok;
    int16_t value;
} x4_i16;
typedef struct {
    int ok;
    int64_t value;
} x4_i64;
typedef struct {
    int ok;
    float value;
} x4_f32;
typedef struct {
    int ok;
    double value;
} x4_f64;

/* A handle of any class is null when there is no object or it could not be read. */
#define x4_is_null(handle) ((handle).raw == 0)
#define x4_same(a, b) ((a).raw == (b).raw)

/* ---- Reads (x4/ only) ---- */

static inline x4_u8 x4_read_u8(uintptr_t address) {
    x4_u8 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, 1);
    return result;
}
static inline x4_i32 x4_read_i32(uintptr_t address) {
    x4_i32 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, 4);
    return result;
}
static inline x4_u32 x4_read_u32(uintptr_t address) {
    x4_u32 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, 4);
    return result;
}
static inline x4_u64 x4_read_u64(uintptr_t address) {
    x4_u64 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, 8);
    return result;
}
static inline x4_i8 x4_read_i8(uintptr_t address) {
    x4_i8 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, sizeof result.value);
    return result;
}
static inline x4_u16 x4_read_u16(uintptr_t address) {
    x4_u16 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, sizeof result.value);
    return result;
}
static inline x4_i16 x4_read_i16(uintptr_t address) {
    x4_i16 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, sizeof result.value);
    return result;
}
static inline x4_i64 x4_read_i64(uintptr_t address) {
    x4_i64 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, sizeof result.value);
    return result;
}
static inline x4_f32 x4_read_f32(uintptr_t address) {
    x4_f32 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, sizeof result.value);
    return result;
}
static inline x4_f64 x4_read_f64(uintptr_t address) {
    x4_f64 result = {0, 0};
    result.ok = read_local((const void *)address, &result.value, sizeof result.value);
    return result;
}
/* A one-byte flag: value is the byte as stored (0 = false). */
static inline x4_bool x4_read_bool(uintptr_t address) {
    x4_bool result = {0, 0};
    uint8_t byte = 0;
    result.ok = read_local((const void *)address, &byte, 1);
    result.value = byte;
    return result;
}
/* An address stored at `address`; 0 when it cannot be read. */
static inline uintptr_t x4_read_address(uintptr_t address) {
    uintptr_t value = 0;
    if (!read_local((const void *)address, &value, 8)) {
        return 0;
    }
    return value;
}
