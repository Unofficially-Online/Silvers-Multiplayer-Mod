/* Pilot inputs, part: the record: its codec, the test plan, the limits check and the Steering target. */

/* ---- The record codec ---- */

/* Record v1, 28 bytes, little endian: version, mode bits, the capture tick's low 16 bits, seven Q15 values
 * (x y z pitch yaw roll, throttle), buttons, a zero byte, the soft target's saved ID. -32768 is not a valid
 * Q15 value, so every client decodes the same integers. */
static int16_t pilot_quantize(float value) {
    if (value > 1.0f) {
        value = 1.0f;
    }
    if (value < -1.0f) {
        value = -1.0f;
    }
    return (int16_t)lrintf(value * 32767.0f);
}
static float pilot_axis(int16_t q) {
    return (float)q / 32767.0f;
}
static void pilot_encode(const pilot_record *r, unsigned char out[PILOT_RECORD_BYTES]) {
    memset(out, 0, PILOT_RECORD_BYTES);
    out[0] = PILOT_RECORD_VERSION;
    out[1] = r->mode;
    out[2] = (unsigned char)r->capture16;
    out[3] = (unsigned char)(r->capture16 >> 8);
    for (unsigned i = 0; i < 7; i++) {
        uint16_t v = (uint16_t)r->q[i];
        out[4 + 2 * i] = (unsigned char)v;
        out[5 + 2 * i] = (unsigned char)(v >> 8);
    }
    out[18] = r->buttons;
    for (unsigned i = 0; i < 8; i++) {
        out[20 + i] = (unsigned char)(r->target >> (8 * i));
    }
}
static int pilot_decode(const unsigned char in[PILOT_RECORD_BYTES], pilot_record *r) {
    if (in[0] != PILOT_RECORD_VERSION || (in[1] & ~PILOT_MODE_KNOWN) || (in[18] & 0xf0) || in[19]) {
        return 0;
    }
    memset(r, 0, sizeof(*r));
    r->mode = in[1];
    r->buttons = in[18];
    r->capture16 = (uint16_t)(in[2] | in[3] << 8);
    for (unsigned i = 0; i < 7; i++) {
        r->q[i] = (int16_t)(uint16_t)(in[4 + 2 * i] | in[5 + 2 * i] << 8);
        if (r->q[i] == INT16_MIN) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 8; i++) {
        r->target |= (uint64_t)in[20 + i] << (8 * i);
    }
    return !(r->target && (r->mode & PILOT_MODE_TARGET_UNMAPPED));
}
static void pilot_hex(const unsigned char *in, unsigned size, char *out) {
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < size; i++) {
        out[2 * i] = digits[in[i] >> 4];
        out[2 * i + 1] = digits[in[i] & 15];
    }
    out[2 * size] = 0;
}
static int pilot_unhex(const char *text, size_t length, unsigned char out[PILOT_RECORD_BYTES]) {
    if (!text || length != 2 * PILOT_RECORD_BYTES) {
        return 0;
    }
    for (unsigned i = 0; i < 2 * PILOT_RECORD_BYTES; i++) {
        char c = text[i];
        unsigned d = c >= '0' && c <= '9'   ? (unsigned)(c - '0')
                     : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10)
                                            : 16;
        if (d > 15) {
            return 0;
        }
        if (i & 1) {
            out[i / 2] = (unsigned char)(out[i / 2] | d);
        } else {
            out[i / 2] = (unsigned char)(d << 4);
        }
    }
    return 1;
}

/* ---- The test plan ---- */

/* Deterministic from (slot, tick) only: 120-tick segments of full forward, forward with half yaw, half
 * forward with half pitch, strafe with half roll, then neutral. Odd slots turn one way, even the other. */
static void pilot_script(unsigned slot, uint64_t tick, uint64_t start, pilot_record *r) {
    memset(r, 0, sizeof(*r));
    r->mode = PILOT_MODE_ASSIST;
    r->capture16 = (uint16_t)tick;
    int16_t full = (slot & 1) ? 32767 : -32767, half = (slot & 1) ? 16384 : -16384;
    switch (tick < start ? 4u : (unsigned)((tick - start) / 120 % 5)) {
        case 0:
            r->q[2] = 32767;
            break;
        case 1:
            r->q[2] = 32767;
            r->q[4] = half;
            break;
        case 2:
            r->q[2] = 16384;
            r->q[3] = half;
            break;
        case 3:
            r->q[0] = full;
            r->q[5] = half;
            break;
        default:
            break;
    }
    r->q[6] = r->q[2];
}

/* ---- Limits and the Steering target ---- */

static int pilot_limits_valid(const float l[8]) {
    for (unsigned i = 0; i < 8; i++) {
        if (i != 1 && !isfinite(l[i])) {
            return 0; /* +368 is not a limit the clamp reads. */
        }
    }
    return l[0] >= 0 && l[3] >= 0 && l[4] >= 0 && l[5] >= 0 && l[6] >= 0 && l[7] >= 0;
}
/* The default control scheme with flight assist, applied to the driven ship's own limits: linear x and y by
 * the lateral limits, z by the forward limit or the reverse limit's magnitude, angular axes 0/1/2 =
 * pitch/yaw/roll. Boost or travel force full forward, as the scheme does. Single precision. */
static float pilot_target(const pilot_record *r, const float l[8], unsigned group, unsigned axis,
                          int *forced) {
    if (group == 0) {
        static const unsigned value[3] = {3, 4, 5}, limit[3] = {6, 5, 7};
        return pilot_axis(r->q[value[axis]]) * l[limit[axis]];
    }
    if (axis == 0) {
        return pilot_axis(r->q[0]) * l[3];
    }
    if (axis == 1) {
        return pilot_axis(r->q[1]) * l[4];
    }
    float z = pilot_axis(r->q[2]);
    if (r->mode & (PILOT_MODE_BOOST | PILOT_MODE_TRAVEL)) {
        z = 1.0f;
        if (forced) {
            *forced = 1;
        }
    }
    return z >= 0 ? z * l[0] : z * fabsf(l[2]);
}
