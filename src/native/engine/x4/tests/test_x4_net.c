/* x4::net (the net lane's Windows calls in the Rust core) in the gate's own test build
 * (build_native_gate.py --test --rust): the Rust calls answer as the same Windows calls made from C, on
 * a loopback UDP socket with datagrams waiting and none, and on a closed socket; the clock lies between
 * two C readings; the constants are winsock2.h's. Loopback only. */
#include "core/gate.c"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

/* ---- The Rust side (src/native/rust/x4/src/net/selftest.rs) ---- */

uint64_t x4_test_net_tick(void);
int x4_test_net_queued(SOCKET s, u_long *queued);
int x4_test_net_error(void);
int x4_test_net_constant(int which);
int x4_test_net_send(SOCKET s, const char *data, size_t capacity, int length);
int x4_test_net_recv(SOCKET s, char *buffer, size_t capacity, int length);
int x4_test_net_random(unsigned char *out, size_t n);
unsigned x4_test_net_rng_flag(void);

/* C's FIONREAD answer and count, and Rust's, on `s`, read until two C readings agree (datagrams
 * arrive on their own time). */
static void test_xn_compare(SOCKET s, u_long *count) {
    u_long c_before = 0, c_after = 0, rs = 0x5a5a5a5a;
    int c_answer = 0, rs_answer = 0;
    for (int round = 0; round < 50; round++) {
        c_answer = ioctlsocket(s, FIONREAD, &c_before);
        rs_answer = x4_test_net_queued(s, &rs);
        int c_again = ioctlsocket(s, FIONREAD, &c_after);
        if (c_answer == c_again && c_before == c_after) {
            break;
        }
        Sleep(20);
    }
    assert(c_answer == 0 && rs_answer == 0);
    assert(rs == c_before && c_before == c_after);
    *count = rs;
}

static void test_xn_sockets(void) {
    WSADATA wsa;
    assert(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    assert(s != INVALID_SOCKET);
    struct sockaddr_in at = {0};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(bind(s, (struct sockaddr *)&at, sizeof at) == 0);
    int at_n = sizeof at;
    assert(getsockname(s, (struct sockaddr *)&at, &at_n) == 0);
    u_long count = 1;
    test_xn_compare(s, &count);
    assert(count == 0);
    static const int sizes[] = {10, 200, 1, 1400};
    char data[1400];
    memset(data, 'x', sizeof data);
    for (int i = 0; i < 4; i++) {
        assert(sendto(s, data, sizes[i], 0, (struct sockaddr *)&at, sizeof at) == sizes[i]);
    }
    int seen = 0;
    for (int i = 0; i < 5; i++) {
        test_xn_compare(s, &count);
        if (count) {
            seen++;
            char in[1500];
            assert(recv(s, in, sizeof in, 0) > 0);
        }
    }
    assert(seen == 4);
    test_xn_compare(s, &count);
    assert(count == 0);
    /* a closed socket: both answer SOCKET_ERROR; Rust's last error is C's */
    closesocket(s);
    u_long c_count = 77, rs_count = 77;
    assert(ioctlsocket(s, FIONREAD, &c_count) == SOCKET_ERROR);
    int c_error = WSAGetLastError();
    WSASetLastError(0);
    assert(x4_test_net_queued(s, &rs_count) == SOCKET_ERROR);
    assert(WSAGetLastError() == c_error && x4_test_net_error() == c_error && c_error == WSAENOTSOCK);
    assert(rs_count == c_count);
    WSASetLastError(WSAEWOULDBLOCK);
    assert(x4_test_net_error() == WSAEWOULDBLOCK);
    WSACleanup();
    printf("x4 net: FIONREAD and the last Winsock error answer as C's (loopback datagrams %d, none, closed "
           "socket)\n",
           seen);
}

static void test_xn_clock_and_constants(void) {
    for (int i = 0; i < 1000; i++) {
        ULONGLONG before = GetTickCount64();
        uint64_t rs = x4_test_net_tick();
        ULONGLONG after = GetTickCount64();
        assert(before <= rs && rs <= after);
    }
    assert(x4_test_net_constant(0) == (int)FIONREAD);
    assert(x4_test_net_constant(1) == SOCKET_ERROR);
    assert(x4_test_net_constant(2) == WSAEWOULDBLOCK);
    assert(x4_test_net_constant(3) == WSAETIMEDOUT);
    printf("x4 net: the clock lies between two C readings; FIONREAD, SOCKET_ERROR, WSAEWOULDBLOCK, "
           "WSAETIMEDOUT "
           "are winsock2.h's\n");
}

/* Two loopback UDP sockets connected to each other. */
static void test_xn_pair(SOCKET *a, SOCKET *b) {
    struct sockaddr_in at[2];
    SOCKET s[2];
    for (int i = 0; i < 2; i++) {
        s[i] = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        assert(s[i] != INVALID_SOCKET);
        memset(&at[i], 0, sizeof at[i]);
        at[i].sin_family = AF_INET;
        at[i].sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        assert(bind(s[i], (struct sockaddr *)&at[i], sizeof at[i]) == 0);
        int n = sizeof at[i];
        assert(getsockname(s[i], (struct sockaddr *)&at[i], &n) == 0);
    }
    assert(connect(s[0], (struct sockaddr *)&at[1], sizeof at[1]) == 0);
    assert(connect(s[1], (struct sockaddr *)&at[0], sizeof at[0]) == 0);
    *a = s[0];
    *b = s[1];
}

/* A datagram cut by a small capacity: both answer SOCKET_ERROR with WSAEMSGSIZE and the same first bytes. */
static void test_xn_cut(SOCKET a, SOCKET b, const char *data) {
    char c_in[16], rs_in[16];
    memset(c_in, 0, sizeof c_in);
    memset(rs_in, 0, sizeof rs_in);
    assert(send(a, data, 100, 0) == 100 && send(a, data, 100, 0) == 100);
    assert(recv(b, c_in, 10, 0) == SOCKET_ERROR);
    int c_error = WSAGetLastError();
    assert(x4_test_net_recv(b, rs_in, sizeof rs_in, 10) == SOCKET_ERROR);
    assert(x4_test_net_error() == c_error && c_error == WSAEMSGSIZE);
    assert(!memcmp(c_in, rs_in, sizeof c_in));
}

static void test_xn_transfer(void) {
    WSADATA wsa;
    assert(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    SOCKET a, b;
    test_xn_pair(&a, &b);
    char data[1400], in[1500];
    for (int i = 0; i < (int)sizeof data; i++) {
        data[i] = (char)(i * 7 + 3);
    }
    static const int sizes[] = {1, 300, 1400};
    for (int i = 0; i < 3; i++) {
        assert(x4_test_net_send(a, data, sizeof data, sizes[i]) == sizes[i]);
        assert(recv(b, in, sizeof in, 0) == sizes[i] && !memcmp(in, data, (size_t)sizes[i]));
        assert(send(a, data, sizes[i], 0) == sizes[i]);
        memset(in, 0, sizeof in);
        assert(x4_test_net_recv(b, in, sizeof in, (int)sizeof in) == sizes[i]);
        assert(!memcmp(in, data, (size_t)sizes[i]));
    }
    test_xn_cut(a, b, data);
    closesocket(a);
    closesocket(b);
    assert(send(a, data, 10, 0) == SOCKET_ERROR);
    int c_error = WSAGetLastError();
    assert(x4_test_net_send(a, data, sizeof data, 10) == SOCKET_ERROR && x4_test_net_error() == c_error);
    assert(recv(b, in, 10, 0) == SOCKET_ERROR);
    c_error = WSAGetLastError();
    assert(x4_test_net_recv(b, in, sizeof in, 10) == SOCKET_ERROR && x4_test_net_error() == c_error);
    assert(c_error == WSAENOTSOCK);
    WSACleanup();
    printf("x4 net: send and recv move the same bytes as C's both ways (1, 300, 1400 bytes), a cut datagram "
           "and a closed socket answer as C's\n");
}

static void test_xn_random(void) {
    unsigned char one[64], two[64], none[1] = {0x5a};
    assert(x4_test_net_rng_flag() == BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    assert(x4_test_net_random(one, sizeof one) == 0 && x4_test_net_random(two, sizeof two) == 0);
    int zeros = 0;
    for (size_t i = 0; i < sizeof one; i++) {
        zeros += !one[i];
    }
    assert(zeros < 16 && memcmp(one, two, sizeof one));
    NTSTATUS c_status = BCryptGenRandom(NULL, none, 0, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    assert(x4_test_net_random(none, 0) == c_status && none[0] == 0x5a);
    printf("x4 net: BCryptGenRandom with the system generator: 64 fresh bytes twice, "
           "an empty request as C's\n");
}

int main(void) {
    test_xn_clock_and_constants();
    test_xn_sockets();
    test_xn_transfer();
    test_xn_random();
    printf("x4 net tests PASS\n");
    return 0;
}
