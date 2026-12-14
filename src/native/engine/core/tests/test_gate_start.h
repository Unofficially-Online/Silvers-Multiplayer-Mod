/* gate.c part 11, the start outside X4: start_gate's argument checks, each bound refused (10) and just
 * inside it reaching X4's verification (11: a test program is never patched), gate.start's answer with
 * every path option (an unstarted gate never installs the pathing pass) and the pathing pass refused on a
 * gate that is not started. Each case puts back what it set. */
typedef struct {
    double numbers[6];
    const char *texts[6];
    double pushed;
} test_gate_start_lua;
static test_gate_start_lua *test_gate_start_seen(void) {
    static test_gate_start_lua seen;
    return &seen;
}
static double test_gate_start_number(lua_State *L, int index) {
    (void)L;
    assert(index >= 1 && index <= 6);
    return test_gate_start_seen()->numbers[index - 1];
}
static const char *test_gate_start_text(lua_State *L, int index, size_t *length) {
    (void)L;
    assert(index >= 1 && index <= 6);
    const char *text = test_gate_start_seen()->texts[index - 1];
    if (length) {
        *length = text ? strlen(text) : 0;
    }
    return text;
}
static void test_gate_start_push(lua_State *L, double value) {
    (void)L;
    test_gate_start_seen()->pushed = value;
}
/* gate.start with the stubs: its answer. */
static double test_gate_start_call(double slot, double port, const char *token, double timeout,
                                   const char *digest, double options) {
    test_gate_start_lua *seen = test_gate_start_seen();
    __typeof__(p_lua_tonumber) old_number = p_lua_tonumber;
    __typeof__(p_lua_tolstring) old_text = p_lua_tolstring;
    __typeof__(p_lua_pushnumber) old_push = p_lua_pushnumber;
    double numbers[6] = {slot, port, 0, timeout, 0, options};
    memcpy(seen->numbers, numbers, sizeof(numbers));
    memset(seen->texts, 0, sizeof(seen->texts));
    seen->texts[2] = token;
    seen->texts[4] = digest;
    seen->pushed = -1;
    p_lua_tonumber = test_gate_start_number;
    p_lua_tolstring = test_gate_start_text;
    p_lua_pushnumber = test_gate_start_push;
    int answers = lua_start(NULL);
    p_lua_tonumber = old_number;
    p_lua_tolstring = old_text;
    p_lua_pushnumber = old_push;
    assert(answers == 1);
    return seen->pushed;
}
/* The argument checks, in start_gate's order, against an unstarted gate of the legacy pair. */
static void test_gate_start_arguments(const char *token, const char *hash) {
    assert(x4gate_start(1, 1023, token, 1000, hash) == 10 && x4gate_start(1, 1024, token, 1000, hash) == 11);
    assert(x4gate_start(1, 65535, token, 1000, hash) == 11);
    assert(x4gate_start(1, 65536, token, 1000, hash) == 10);
    assert(x4gate_start(1, 12345, token, 999, hash) == 10);
    assert(x4gate_start(1, 12345, token, 300000, hash) == 11);
    assert(x4gate_start(1, 12345, token, 300001, hash) == 10);
    assert(x4gate_start(2, 12345, token, 1000, hash) == 11);
    assert(x4gate_start(3, 12345, token, 1000, hash) == 10);
    assert(x4gate_start(1, 12345, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 1000, hash) == 10);
    assert(x4gate_start(1, 12345, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 1000, hash) == 10);
    assert(x4gate_start(1, 12345, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaA", 1000, hash) == 10);
    assert(x4gate_start(1, 12345, NULL, 1000, hash) == 10 && x4gate_start(1, 12345, token, 1000, NULL) == 10);
    assert(x4gate_start(1, 12345, token, 1000, hash + 1) == 10);
    const char *wrong = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbg";
    assert(x4gate_start(1, 12345, token, 1000, wrong) == 10);
    used = 1;
    assert(x4gate_start(1, 12345, token, 1000, hash) == 10);
    used = 0;
    __typeof__(wire_lookahead) lookahead = wire_lookahead;
    wire_lookahead = 1; /* a lookahead window needs protocol 3 */
    assert(x4gate_start(1, 12345, token, 1000, hash) == 10);
    wire_lookahead = lookahead;
    __typeof__(wcg.armed) armed = wcg.armed;
    wcg.armed = 1; /* so does a connection group */
    assert(x4gate_start(1, 12345, token, 1000, hash) == 10);
    wcg.armed = armed;
}
static void test_gate_start(void) {
    const char *token = "0123456789abcdef0123456789abcdef";
    const char *hash = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
    __typeof__(wire_version) version = wire_version;
    __typeof__(wire_clients) clients = wire_clients;
    __typeof__(stats.active) active = stats.active;
    __typeof__(ui_thread) thread = ui_thread;
    unsigned port = remote_port, timeout = timeout_ms, options = path_options;
    int mode = boot_mode, path = path_installed;
    uint64_t word = original_word;
    wire_version = 2;
    wire_clients = 2;
    stats.active = 0;
    assert(!used && !installed);
    test_gate_start_arguments(token, hash);
    /* gate.start: the start's own answer whatever the path options (they apply to a started gate only). */
    assert(test_gate_start_call(1, 12345, token, 1000, hash, 0) == 11);
    assert(test_gate_start_call(1, 12345, token, 1000, hash, 1) == 11);
    assert(test_gate_start_call(1, 12345, token, 1000, hash, 7.5) == 11);
    assert(test_gate_start_call(0, 12345, token, 1000, hash, 2) == 10);
    assert(test_gate_start_call(1, 1023.9, token, 1000, hash, 0) == 10); /* the port as C's unsigned: 1023 */
    assert(test_gate_start_call(1, 1024.9, token, 1000, hash, 0) == 11);
    assert(test_gate_start_call(1, 12345, token, 1000, NULL, 0) == 10);
    /* A refused start sets none of the session's fields. */
    assert(!installed && !used && !stats.active && ui_thread == thread && remote_port == port &&
           timeout_ms == timeout && boot_mode == mode && original_word == word);
    /* The pathing pass: never on a gate that is not started, nor off its UI thread. */
    assert(!enable_path_experiment(1) && !enable_path_experiment(2));
    stats.active = 1;
    ui_thread = GetCurrentThreadId() + 1;
    assert(!enable_path_experiment(1));
    assert(path_installed == path && path_options == options);
    ui_thread = thread;
    stats.active = active;
    wire_version = version;
    wire_clients = clients;
}
