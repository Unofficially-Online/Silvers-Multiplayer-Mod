/* Render midstep, part: the conditions X4 draws under (graphics, Streamline, frame generation,
 * throttle). */

/* ---- The conditions X4 draws under ---- */

static unsigned char rmid_byte(unsigned rva) {
    unsigned char b = 0;
    read_local(X4P(rva), &b, 1);
    return b;
}
static unsigned char *rmid_frame_object(void) {
    unsigned char *f = NULL;
    read_local(X4P(RMID_FRAME), &f, 8);
    return f;
}
/* 1 when X4 would draw this frame as the midstep replays it: rendering on, no graphics change pending. */
static int rmid_gfx_ok(unsigned char *frame) {
    uint32_t flags = 0;
    unsigned char render = 0;
    void *worker = NULL;
    return frame && read_local(frame + RMID_FRAME_RENDER, &render, 1) && render &&
           read_local(X4P(RMID_GFX_FLAGS), &flags, 4) && !(flags & RMID_GFX_PENDING) &&
           read_local(X4P(RMID_MOVEWORKER), &worker, 8) && worker;
}
/* Streamline's state (its bytes 0, 3, 4, 5 for the status) or NULL. */
static unsigned char rmid_sl_bytes[4];
static unsigned char *rmid_streamline(void) {
    unsigned char *helper = NULL, *inner = NULL;
    if (!read_local(X4P(RMID_STREAMLINE), &helper, 8) || !helper || !read_local(helper + 0x30, &inner, 8) ||
        !inner) {
        return NULL;
    }
    unsigned char b[6] = {0};
    if (!read_local(inner, b, 6)) {
        return NULL;
    }
    rmid_sl_bytes[0] = b[0];
    rmid_sl_bytes[1] = b[3];
    rmid_sl_bytes[2] = b[4];
    rmid_sl_bytes[3] = b[5];
    return inner;
}
/* FrameTick's Reflex sleep and DLSS-G paths or AMD frame generation: no midstep frame. Streamline merely on
 * is fine: the midstep's draw takes a new frame token first, as FrameTick does. */
static int rmid_streamline_on(void) {
    unsigned char *inner = rmid_streamline(), *fg = NULL, gen = 0;
    if (inner && rmid_sl_bytes[0] && rmid_sl_bytes[1] && rmid_sl_bytes[2]) {
        return 1;
    }
    return read_local(X4P(RMID_FRAMEGEN), &fg, 8) && fg && read_local(fg + RMID_FRAMEGEN_ON, &gen, 1) && gen;
}
/* FrameTick's start for the midstep's frame: with Streamline on, a new frame token (an error is only counted,
 * as FrameTick only logs it), and the byte that has RenderView tag this frame's resources. Main thread. */
static uint64_t rmid_tokens, rmid_token_errors;
static void rmid_frame_token(void) {
    unsigned char *inner = rmid_streamline();
    if (!inner || !rmid_sl_bytes[0]) {
        return;
    }
    typedef int (*new_token_fn)(void *, const void *);
    new_token_fn fn = NULL;
    if (!read_local(X4P(RMID_SL_NEW_TOKEN), &fn, 8) || !fn) {
        ++rmid_token_errors;
        return;
    }
    if (fn(inner + RMID_SL_TOKEN, NULL)) {
        ++rmid_token_errors;
    }
    void *token = *(void **)(inner + RMID_SL_TOKEN);
    if (token) {
        void (**vt)(void *) = *(void (***)(void *))token;
        if (vt && vt[0]) {
            vt[0](token);
        }
    }
    inner[RMID_SL_FRAME] = 1;
    ++rmid_tokens;
}
static int rmid_throttled(void) {
    return rmid_byte(RMID_THROTTLE) && (!rmid_byte(RMID_APP_ACTIVE) || rmid_byte(RMID_SUSPENDED));
}
