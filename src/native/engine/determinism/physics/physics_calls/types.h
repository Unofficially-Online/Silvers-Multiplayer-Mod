/* Physics calls, part: the two sites (the code in front of each call, checked before it is switched) and the
 * layout of the slots and counters on our second page. C in both builds: the kept C part and the Rust module
 * read them. */

#define PHYC_SITES 2u
#define PHYC_PAGE 0x1000u /* the stubs; behind it, on a page of its own, the slots and the counters */
static const struct {
    unsigned rva, before;
    unsigned char bytes[25];
} phyc_sites[PHYC_SITES] = {
        {0xc5eb1u,
         12,
         {0x90, 0x40, 0x84, 0xf6, 0x0f, 0x85, 0xb5, 0x00, 0x00, 0x00, 0x33,
          0xc9}}, /* nop; test sil,sil; jne out; xor ecx,ecx */
        {0xb9136u, 25, {0xf0, 0x0f, 0xc1, 0x8f, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x74, 0x24, 0x20,
                        0x83, 0xf9, 0x01, 0x75, 0x0d, 0x48, 0x8b, 0x8f, 0xc0, 0x00, 0x00, 0x00}}};
typedef struct {
    void *slot[PHYC_SITES];
    void *set_event;
    volatile uint64_t yields, spared, signalled;
} phyc_data;
