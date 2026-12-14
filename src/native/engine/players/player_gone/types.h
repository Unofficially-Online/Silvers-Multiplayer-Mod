/* Player gone, part: the four flush calls (their 9.00 RVAs, the code before each, the target), the stub and
 * page sizes and the guard's function type (this module's test reads them; both builds). */

#define PGONE_TARGET 0x719e90u
#define PGONE_SITES 4u
#define PGONE_STUB 16u
#define PGONE_PAGE 0x1000u
#define PGONE_NOTES 4
static const unsigned pgone_sites[PGONE_SITES] = {0x725d13u, 0x727533u, 0x7283a3u, 0x7294e1u};
/* From site-0x18: lea rcx,[rax+0x230]; jne +7 | lea rcx,[rip+d32] | lea rdx,[rsp+0x20]; mov rcx,[rcx] |
 * call rel32. */
static const unsigned char pgone_head[9] = {0x48, 0x8d, 0x88, 0x30, 0x02, 0x00, 0x00, 0x75, 0x07};
static const unsigned char pgone_mid[8] = {0x48, 0x8d, 0x54, 0x24, 0x20, 0x48, 0x8b, 0x09};

typedef void (*pgone_fn)(void *player, void *objects);
