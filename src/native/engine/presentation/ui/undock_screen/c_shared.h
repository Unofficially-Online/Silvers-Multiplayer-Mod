/* Undock screen, part kept in C in both builds: the raise's first instruction (the tests read it). */

static const unsigned char udscr_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x08}; /* mov [rsp+8],rbx */
