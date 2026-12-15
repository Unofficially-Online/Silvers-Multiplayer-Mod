/* Raw bank access for the C allocator and the stand-in map in either build. */
#pragma once

static unsigned char *idm_bank(unsigned char *map, unsigned b) {
    return *(unsigned char *volatile *)(map + IDM_F_BANKS + b * 8u);
}
static uint32_t idm_bank_slots(unsigned b) {
    return b == IDM_BANKS - 1u ? IDM_BANK_SLOTS - 1u : IDM_BANK_SLOTS;
}
/* Entry e (0..2) of the group of a bank-relative index i. */
static unsigned char *idm_group(unsigned char *bank, uint32_t i, unsigned *e) {
    *e = i % 3u;
    return bank + (size_t)(i / 3u) * 0x20u;
}
static int idm_used(unsigned char *bank, uint32_t i) {
    unsigned e;
    unsigned char *g = idm_group(bank, i, &e);
    return (*(volatile uint32_t *)(g + 0x1c) >> (16u + 4u * e)) & 1u;
}
static uint32_t idm_generation(unsigned char *bank, uint32_t i) {
    unsigned e;
    unsigned char *g = idm_group(bank, i, &e);
    return (*(volatile uint32_t *)(g + 0x18u + (e >> 1) * 4u) >> ((e & 1u) * 16u)) & 0xffffu;
}
