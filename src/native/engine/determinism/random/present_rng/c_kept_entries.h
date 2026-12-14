/* Present RNG, part kept in C in both builds: X4's two hooked entries (rva, head length, pin, head bytes) and
 * the handler types. The kept install (c_kept.h) reads it; tools/dev/x4_build_table.py reads its byte lines.
 */

// clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
typedef uint64_t (*prng_effect_fn)(void *,void *,void *,void *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
typedef void (*prng_combat_fn)(void *);
static const struct {unsigned rva,head;const char *name,*sha;unsigned char bytes[8];} prng_entries[PRNG_ENTRIES]={
    {0xd73e00u,7u,"effect","07d1024abc993fdf578f3bd51d40105535a398f85a8c88abc790cafd0d78fc4c",{0x48,0x8b,0xc4,0x4c,0x89,0x48,0x20}},  /* mov rax,rsp; mov [rax+0x20],r9 */
    {0x70d280u,5u,"combat","11ca55fd0e0c360e29df6fce3dd25ef0b3ea67b412d8aaaad851b73847f46473",{0x48,0x89,0x4c,0x24,0x08}}};       /* mov [rsp+8],rcx */
// clang-format on
