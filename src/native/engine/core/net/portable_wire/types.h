/* Portable wire, part: packet limits and reply codes shared by both selections. */

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* ---- Packets ---- */

#define PORTABLE_WIRE_FRAME_MAX 4096u
#define PORTABLE_WIRE_PACKET_MAX 8448u
enum portable_wire_result {
    PW_INVALID = -1,
    PW_IGNORE = 0,
    PW_GO = 1,
    PW_STOP = 2,
    PW_FAILED = 3,
    PW_CLOSED = 4
};
