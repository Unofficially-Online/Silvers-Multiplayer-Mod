/* Nav search, kept C part (both builds; RESHAPE CORE-REQUESTS "nav_search"): X4's seven entry bytes, the ten
 * calls of the search with the limit each passes, and our page (it stays after the restore: a thread may be
 * inside). */

static const unsigned char navs_original[7] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08};
/* The ten calls of 0x108cc00 (E8 rel32) and the limit each passes (a double constant of .rdata). */
static const struct {
    unsigned site, limit;
} navs_calls[NAVS_CALLERS] = {{0x53b8bau, X4_RVA_RDATA_DOUBLE_0_1}, {0x53b916u, X4_RVA_RDATA_DOUBLE_0_1},
                              {0x579802u, X4_RVA_RDATA_DOUBLE_0_1}, {0x57983au, X4_RVA_RDATA_DOUBLE_0_1},
                              {0x8b2ca8u, X4_RVA_RDATA_DOUBLE_0_1}, {0xa33a83u, X4_RVA_RDATA_DOUBLE_0_01},
                              {0xebe0b3u, X4_RVA_RDATA_DOUBLE_0_1}, {0xecc808u, X4_RVA_RDATA_DOUBLE_0_1},
                              {0xecc849u, X4_RVA_RDATA_DOUBLE_0_1}, {0xecc887u, X4_RVA_RDATA_DOUBLE_0_1}};
static unsigned char *navs_page;
