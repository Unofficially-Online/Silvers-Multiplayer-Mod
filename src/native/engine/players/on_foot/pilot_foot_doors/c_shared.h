/* Pilot foot doors, part: what the C tests read of it in both builds: the presence test's first instruction as
 * X4 has it (the Rust module reads it through an import). */

static const unsigned char pfdoor_head[5] = {0x48, 0x89, 0x4c, 0x24, 0x08}; /* mov [rsp+8],rcx */
