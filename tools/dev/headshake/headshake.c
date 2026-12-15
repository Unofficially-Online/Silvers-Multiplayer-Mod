/* headshake: a test-only FreeTrack client DLL (FreeTrackClient64.dll) that returns a SCRIPTED head pose.

   Purpose: the harshest cheap test of the "one PC's camera leaks into the simulation" desync family. X4 loads a
   FreeTrack client from the folder named in HKCU\Software\FreeTrack\FreeTrackClient\Path (X4 9.00: 0xf370c0, called
   from the head tracker manager's init 0xf36850 at GameClient::Init; it needs the exports FTGetData, FTGetDllVersion
   and FTProvider). With one loaded, X4 makes FreeTrack the active head tracker (manager+0x3b8); every frame FrameTick
   updates it (VR::FreeTrack::vfunc1 0xf37430 calls FTGetData) and UniverseFrameUpdate slot 3 -> 0x9fd870 -> 0x97fe50
   writes the pose into the player camera (+0x590 local position) inside the simulation frame. A wobbling head that is
   DIFFERENT on every client therefore shows every camera read that is still left in the simulation.

   Our own code. The FreeTrack client interface is a public convention (the FreeTrackData layout below, units radians
   and millimetres); nothing here is taken from any other project.

   SAFETY: INERT UNLESS THE PROCESS OPTS IN. The registry key is per Windows user, so EVERY X4 started by that user
   while it is set loads this DLL. The DLL therefore refuses to load (DllMain returns FALSE on DLL_PROCESS_ATTACH, so
   X4's LoadLibraryW returns NULL) unless a valid file `shake.cfg` sits in the folder of the process's own executable
   (a test client's view folder, <lanes>\c<k>\X4.exe; never a Steam or installed game folder). X4 then takes exactly its
   "no DLL at that path" branch of 0xf370c0: tracker+0x90 = NULL, +0x8c = 0, the init returns 0 and FreeTrack is never
   made the active tracker: the same state as without the registry key. A missing, unreadable, oversized or malformed
   shake.cfg (unknown key, missing seed, value out of range) also refuses. tests/test_headshake.py proves this.

   shake.cfg (key=value lines, '#' comments):
     seed=<1..1000000>        required: the per-client seed (phases and rates differ per seed)
     amplitude=<0..2>         scale of the seated head range below (default 1)
     rate=<0.1..10>           base wobble rate in Hz (default 2)
     alternate_mm=<0..60>     an extra +-x offset that flips on every FTGetData call, like an alternate-eye VR
                              renderer (default 30)
   Seated head range at amplitude 1: yaw +-0.35 rad, pitch +-0.20, roll +-0.08; x +-60 mm, y +-40, z +-50.
   When loaded it writes shake.log beside shake.cfg (its settings, then one line at the first FTGetData call).

   Build (Zig 0.15.2): zig cc -target x86_64-windows-gnu -shared -O2 headshake.c -o FreeTrackClient64.dll */
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HS_API __declspec(dllexport)

typedef struct {
    uint32_t dataID;
    int32_t camWidth, camHeight;
    float yaw, pitch, roll, x, y, z;
    float rawyaw, rawpitch, rawroll, rawx, rawy, rawz;
    float x1, y1, x2, y2, x3, y3, x4, y4;
} FreeTrackData; /* 0x5c bytes: X4 keeps it at tracker+0x30..+0x8b */

typedef struct {
    int seed;
    double amplitude, rate, alternate_mm;
} ShakeCfg;

static ShakeCfg g_cfg;
static wchar_t g_dir[MAX_PATH];
static LARGE_INTEGER g_t0, g_freq;
static uint32_t g_calls;
static int g_started;

/* 0 = valid; otherwise the reason it is refused. text is NUL-terminated. */
static int parse_cfg(const char *text, ShakeCfg *out)
{
    ShakeCfg c = {0, 1.0, 2.0, 30.0};
    int have_seed = 0;
    const char *p = text;
    while (*p) {
        char line[128];
        size_t n = strcspn(p, "\r\n");
        if (n >= sizeof line)
            return 1;
        memcpy(line, p, n);
        line[n] = 0;
        p += n;
        while (*p == '\r' || *p == '\n')
            p++;
        char *s = line;
        while (*s == ' ' || *s == '\t')
            s++;
        if (!*s || *s == '#')
            continue;
        char *eq = strchr(s, '=');
        if (!eq)
            return 2;
        *eq = 0;
        char *key = s, *val = eq + 1, *end;
        for (char *k = eq - 1; k >= key && (*k == ' ' || *k == '\t'); k--)
            *k = 0;
        double v = strtod(val, &end);
        while (*end == ' ' || *end == '\t')
            end++;
        if (end == val || *end)
            return 3;
        if (!strcmp(key, "seed")) {
            if (v < 1 || v > 1000000 || v != floor(v))
                return 4;
            c.seed = (int)v;
            have_seed = 1;
        } else if (!strcmp(key, "amplitude")) {
            if (!(v >= 0 && v <= 2))
                return 5;
            c.amplitude = v;
        } else if (!strcmp(key, "rate")) {
            if (!(v >= 0.1 && v <= 10))
                return 6;
            c.rate = v;
        } else if (!strcmp(key, "alternate_mm")) {
            if (!(v >= 0 && v <= 60))
                return 7;
            c.alternate_mm = v;
        } else {
            return 8;
        }
    }
    if (!have_seed)
        return 9;
    *out = c;
    return 0;
}

/* The folder of the process's executable (with a trailing backslash) into dir; 0 on failure. */
static int exe_dir(wchar_t *dir, DWORD cap)
{
    DWORD n = GetModuleFileNameW(NULL, dir, cap);
    if (n == 0 || n >= cap)
        return 0;
    while (n > 0 && dir[n - 1] != L'\\' && dir[n - 1] != L'/')
        n--;
    if (n == 0)
        return 0;
    dir[n] = 0;
    return 1;
}

static int read_cfg(const wchar_t *dir, ShakeCfg *out)
{
    wchar_t path[MAX_PATH + 16];
    if (wcslen(dir) + 10 >= MAX_PATH)
        return 0;
    wcscpy(path, dir);
    wcscat(path, L"shake.cfg");
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    char buf[4097];
    DWORD got = 0;
    BOOL ok = ReadFile(h, buf, sizeof buf - 1, &got, NULL);
    DWORD more = 0;
    char probe;
    BOOL ok2 = ok && got == sizeof buf - 1 ? ReadFile(h, &probe, 1, &more, NULL) : TRUE;
    CloseHandle(h);
    if (!ok || !ok2 || more)
        return 0;
    buf[got] = 0;
    if (strlen(buf) != got)
        return 0; /* a NUL inside: not a text file */
    return parse_cfg(buf, out) == 0;
}

static void log_line(const char *text)
{
    wchar_t path[MAX_PATH + 16];
    if (wcslen(g_dir) + 10 >= MAX_PATH)
        return;
    wcscpy(path, g_dir);
    wcscat(path, L"shake.log");
    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    DWORD put;
    WriteFile(h, text, (DWORD)strlen(text), &put, NULL);
    CloseHandle(h);
}

static uint64_t splitmix(uint64_t *s)
{
    uint64_t z = (*s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

static double unit(uint64_t *s) { return (double)(splitmix(s) >> 11) / 9007199254740992.0; }

/* The scripted pose at time t (seconds) for call number `call` (0, 1, 2, ...). Deterministic in (cfg, t, call). */
static void pose(const ShakeCfg *c, double t, uint32_t call, FreeTrackData *d)
{
    static const double mul[6] = {1.0, 1.37, 0.71, 1.11, 0.83, 0.57};
    static const double range[6] = {0.35, 0.20, 0.08, 60.0, 40.0, 50.0};
    uint64_t s = (uint64_t)c->seed * 0x2545f4914f6cdd1dull;
    double f = c->rate * (0.85 + 0.30 * unit(&s));
    double v[6];
    for (int i = 0; i < 6; i++) {
        double phase = 6.283185307179586 * unit(&s);
        v[i] = c->amplitude * range[i] * sin(6.283185307179586 * f * mul[i] * t + phase);
    }
    v[3] += (call & 1) ? c->alternate_mm : -c->alternate_mm;
    memset(d, 0, sizeof *d);
    d->dataID = call + 1;
    d->camWidth = 640;
    d->camHeight = 480;
    d->yaw = d->rawyaw = (float)v[0];
    d->pitch = d->rawpitch = (float)v[1];
    d->roll = d->rawroll = (float)v[2];
    d->x = d->rawx = (float)v[3];
    d->y = d->rawy = (float)v[4];
    d->z = d->rawz = (float)v[5];
}

HS_API BOOL __stdcall FTGetData(FreeTrackData *data)
{
    if (!data)
        return FALSE;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!g_started) {
        g_started = 1;
        g_t0 = now;
        log_line("headshake: first FTGetData call\r\n");
    }
    double t = (double)(now.QuadPart - g_t0.QuadPart) / (double)g_freq.QuadPart;
    pose(&g_cfg, t, g_calls++, data);
    return TRUE;
}

HS_API const char *__stdcall FTGetDllVersion(void) { return "1.0.0.0"; }
HS_API const char *__stdcall FTProvider(void) { return "x4mp headshake (scripted test pose)"; }
HS_API void __stdcall FTReportName(int name) { (void)name; }

/* Test entry (tests/test_headshake.py): the pose for an explicit seed and time; X4 never asks for it. */
HS_API void __stdcall HSTestPose(int seed, double t, uint32_t call, FreeTrackData *data)
{
    ShakeCfg c = g_cfg;
    c.seed = seed;
    pose(&c, t, call, data);
}

/* Test entry: the parser's verdict on a text (0 = valid). */
HS_API int __stdcall HSTestParse(const char *text)
{
    ShakeCfg c;
    return parse_cfg(text, &c);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    /* The opt-in: no valid shake.cfg beside this process's executable -> refuse to load (X4: "no tracker"). */
    if (!exe_dir(g_dir, MAX_PATH) || !read_cfg(g_dir, &g_cfg))
        return FALSE;
    DisableThreadLibraryCalls(inst);
    QueryPerformanceFrequency(&g_freq);
    char line[200];
    snprintf(line, sizeof line, "headshake: loaded seed=%d amplitude=%g rate=%g alternate_mm=%g\r\n", g_cfg.seed,
             g_cfg.amplitude, g_cfg.rate, g_cfg.alternate_mm);
    log_line(line);
    return TRUE;
}
