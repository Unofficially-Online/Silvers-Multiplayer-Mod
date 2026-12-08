/* Camera anchor, part: orbit: the key map and the turned chase pose. */

/* ---- Orbit (free look) ---- */

/* The chase pose turned by the orbit: R = Ry(yaw) Rx(pitch); eye R (0, up s, -back s); rows R e_k
 * (the camera's axes in the anchor's frame); every fourth float kept. yaw = pitch = 0, s = 1: the chase. */
static void camfol_pose_local(const float now[16], float out[16]) {
    const double cy = cos(camfol_yaw), sy = sin(camfol_yaw), cp = cos(camfol_pitch), sp = sin(camfol_pitch);
    const double r[3][3] = {{cy, sy * sp, sy * cp}, {0, cp, -sp}, {-sy, cy * sp, cy * cp}};
    const double eye[3] = {0, camfol_up * camfol_scale, -camfol_back * camfol_scale};
    memcpy(out, now, 64);
    for (unsigned i = 0; i < 3; i++) {
        out[i] = (float)(r[i][0] * eye[0] + r[i][1] * eye[1] + r[i][2] * eye[2]);
    }
    for (unsigned k = 0; k < 3; k++) {
        for (unsigned i = 0; i < 3; i++) {
            out[4 + 4 * k + i] = (float)r[i][k];
        }
    }
}
/* 2 held now, 1 pressed since the last query only (the low bit: a scripted tap between ticks), 0 neither. */
static int camfol_key_state(int vk) {
    if (!vk) {
        return 0;
    }
    SHORT state = (camfol_key_override ? camfol_key_override : GetAsyncKeyState)(vk);
    return (state & 0x8000) ? 2 : (state & 1) ? 1 : 0;
}
/* A key map from the probe, before the first call: each entry a virtual key 1..254, the modifier also 0. */
static int camfol_keys_set(const int keys[CAMFOL_KEYS]) {
    if (camfol_calls) {
        return 0;
    }
    for (unsigned i = 0; i < CAMFOL_KEYS; i++) {
        if (keys[i] < (i == CAMFOL_KEY_MOD ? 0 : 1) || keys[i] > 254) {
            return 0;
        }
    }
    for (unsigned i = 1; i < CAMFOL_KEYS; i++) {
        for (unsigned j = i + 1; j < CAMFOL_KEYS; j++) {
            if (keys[i] == keys[j]) {
                return 0;
            }
        }
    }
    memcpy(camfol_keys, keys, sizeof(camfol_keys));
    return 1;
}
/* This X4 window has the focus: two clients on one PC must not share a keyboard. */
static int camfol_foreground(void) {
    if (camfol_foreground_override) {
        return camfol_foreground_override > 0;
    }
    HWND window = GetForegroundWindow();
    DWORD pid = 0;
    return window && GetWindowThreadProcessId(window, &pid) && pid == GetCurrentProcessId();
}
/* One tick of key map input; 1 when the pose changed. Every key of the map is read every tick, so a
 * press without the modifier or while another window had the focus leaves no stale low bit behind;
 * keys are only recorded (input mask, taps) while this window is in the foreground. */
static int camfol_orbit_input(uint64_t tick) {
    camfol_input_fg = camfol_input_mod = camfol_input_mask = 0;
    if (!camfol_orbit) {
        return 0;
    }
    const int mod = !camfol_keys[CAMFOL_KEY_MOD] || camfol_key_state(camfol_keys[CAMFOL_KEY_MOD]);
    unsigned seen = 0, tapped = 0;
    for (unsigned i = 1; i < CAMFOL_KEYS; i++) {
        const int s = camfol_key_state(camfol_keys[i]);
        if (s) {
            seen |= 1u << i;
        }
        if (s == 1) {
            ++tapped;
        }
    }
    if (!(camfol_input_fg = camfol_foreground() != 0)) {
        return 0;
    }
    camfol_input_mod = mod != 0;
    camfol_input_mask = seen;
    camfol_taps += tapped;
    if (!mod) {
        return 0;
    }
    const double step = 1.5 * 3.14159265358979323846 / 180.0, limit = 80.0 * 3.14159265358979323846 / 180.0;
    double yaw = camfol_yaw, pitch = camfol_pitch, scale = camfol_scale;
    const unsigned m = camfol_input_mask;
    if (m & (1u << CAMFOL_KEY_RESET)) {
        yaw = pitch = 0;
        scale = 1;
    } else {
        if (m & (1u << CAMFOL_KEY_YAW_LEFT)) {
            yaw -= step;
        }
        if (m & (1u << CAMFOL_KEY_YAW_RIGHT)) {
            yaw += step;
        }
        if (m & (1u << CAMFOL_KEY_PITCH_UP)) {
            pitch += step;
        }
        if (m & (1u << CAMFOL_KEY_PITCH_DOWN)) {
            pitch -= step;
        }
        if (m & (1u << CAMFOL_KEY_ZOOM_OUT)) {
            scale *= 1.02;
        }
        if (m & (1u << CAMFOL_KEY_ZOOM_IN)) {
            scale /= 1.02;
        }
    }
    if (pitch > limit) {
        pitch = limit;
    }
    if (pitch < -limit) {
        pitch = -limit;
    }
    if (scale < 0.25) {
        scale = 0.25;
    }
    if (scale > 20.0) {
        scale = 20.0;
    }
    yaw = fmod(yaw, 2 * 3.14159265358979323846);
    if (yaw == camfol_yaw && pitch == camfol_pitch && scale == camfol_scale) {
        return 0;
    }
    camfol_yaw = yaw;
    camfol_pitch = pitch;
    camfol_scale = scale;
    camfol_last_move = tick;
    return 1;
}
