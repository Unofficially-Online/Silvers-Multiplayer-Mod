/* NAT, kept C part: nat_msg_addf (a variadic format: the tests build messages with it). Included by
 * core/net/nat.h at this spot, and by nat/rust.h. */
static inline void nat_msg_addf(nat_msg *m, const char *format, ...) {
    va_list list;
    va_start(list, format);
    if (m->length + 1 >= NAT_DATAGRAM_MAX) {
        m->bad = 1;
    } else {
        m->data[m->length++] = '|';
        int n = vsnprintf(m->data + m->length, NAT_DATAGRAM_MAX - m->length, format, list);
        if (n < 0 || (size_t)n >= NAT_DATAGRAM_MAX - m->length) {
            m->bad = 1;
        } else {
            m->length += (size_t)n;
        }
    }
    va_end(list);
}
