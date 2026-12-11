/* Render frames, kept C part: what the Rust module reaches as imports and cannot spell itself.
 *   rf_display_query   the game window's display (the window walk's callback and the monitor calls have no
 *                      x4::os form); in every Rust-bridge build, as the imports are compiled for every module
 *   lookahead_held     the lookahead ring's look for a tick (test_render_frames calls it too); the C arm
 *                      defines it in presentation/render/render_frames/frame.h
 * The C-only build defines nothing here. */

#if defined(X4MP_RUST_RENDER_FRAMES) || defined(X4_RUST_BRIDGE) || defined(X4MP_RUST_SHELL_CHECK)
/* A visible, unowned window of at least 320 x 200 (rf_window_of in the C arm). */
static BOOL CALLBACK rf_display_window_of(HWND window, LPARAM out) {
    RECT r;
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) || !GetClientRect(window, &r) ||
        r.right - r.left < 320 || r.bottom - r.top < 200) {
        return TRUE;
    }
    HWND *found; /* the LPARAM's bits are the caller's HWND address (no pointer cast) */
    memcpy(&found, &out, sizeof(found));
    *found = window;
    return FALSE;
}
/* The calling thread's game window: whether it is in front and its display's refresh rate (rf_display_look's
 * walk in the C arm). No window: refresh 0, focused. */
static void rf_display_query(unsigned *refresh, int *focused) {
    HWND window = NULL;
    EnumThreadWindows(GetCurrentThreadId(), rf_display_window_of, (LPARAM)&window);
    if (!window) {
        *refresh = 0;
        *focused = 1;
        return;
    }
    HWND front = GetForegroundWindow();
    DWORD pid = 0;
    if (front) {
        GetWindowThreadProcessId(front, &pid);
    }
    *focused = front && pid == GetCurrentProcessId();
    MONITORINFOEXW info;
    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);
    DEVMODEW mode;
    memset(&mode, 0, sizeof(mode));
    mode.dmSize = sizeof(mode);
    HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY);
    void *info_head = &info; /* MONITORINFOEXW starts with MONITORINFO's fields */
    *refresh = monitor && GetMonitorInfoW(monitor, info_head) &&
                               EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)
                       ? (unsigned)mode.dmDisplayFrequency
                       : 0;
}
#endif

#ifdef X4MP_RUST_RENDER_FRAMES
static int lookahead_held(uint64_t tick) {
    const lookahead_permit *e = &lookahead_permits[tick % LOOKAHEAD_RING];
    return e->used && e->tick == tick;
}
#endif
