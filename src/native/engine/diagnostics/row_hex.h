#ifndef X4MP_ROW_HEX_H
#define X4MP_ROW_HEX_H

/* Bytes as lowercase hex into out (2 * n + 1 chars). */
static void row_hex_bytes(char *out, const unsigned char *bytes, unsigned n) {
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < n; i++) {
        out[2 * i] = digits[bytes[i] >> 4];
        out[2 * i + 1] = digits[bytes[i] & 15];
    }
    out[2 * n] = 0;
}

#endif
