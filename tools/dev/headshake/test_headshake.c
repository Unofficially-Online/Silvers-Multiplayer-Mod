/* Test driver of headshake.c (tests/test_headshake.py builds both into one temp folder and runs this exe there).

   test_headshake refuse   -> LoadLibrary of FreeTrackClient64.dll beside this exe must FAIL (the opt-in is absent or
                              invalid), the way X4's 0xf370c0 sees it: NULL module, so no tracker. Prints 'refused'.
   test_headshake accept   -> it must load, export the three names X4 asks for, return TRUE and a moving pose within the
                              seated range, differ per seed and per alternate call, and repeat exactly for one (seed,t,call).
                              Prints 'accepted' and 'failures=N'. */
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint32_t dataID;
    int32_t camWidth, camHeight;
    float yaw, pitch, roll, x, y, z;
    float rawyaw, rawpitch, rawroll, rawx, rawy, rawz;
    float x1, y1, x2, y2, x3, y3, x4, y4;
} FreeTrackData;

typedef BOOL(__stdcall *GetDataFn)(FreeTrackData *);
typedef const char *(__stdcall *StrFn)(void);
typedef void(__stdcall *PoseFn)(int, double, uint32_t, FreeTrackData *);
typedef int(__stdcall *ParseFn)(const char *);

static int failures;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static HMODULE load_beside(void)
{
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    while (n > 0 && path[n - 1] != L'\\')
        n--;
    path[n] = 0;
    wcscat(path, L"FreeTrackClient64.dll");
    return LoadLibraryW(path);
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    HMODULE m = load_beside();
    if (!strcmp(argv[1], "refuse")) {
        if (m) {
            printf("FAIL: loaded without a valid shake.cfg\n");
            return 1;
        }
        printf("refused error=%lu\n", GetLastError());
        return 0;
    }
    if (!m) {
        printf("FAIL: refused with a valid shake.cfg (error %lu)\n", GetLastError());
        return 1;
    }
    GetDataFn get = (GetDataFn)(void *)GetProcAddress(m, "FTGetData");
    StrFn ver = (StrFn)(void *)GetProcAddress(m, "FTGetDllVersion");
    StrFn prov = (StrFn)(void *)GetProcAddress(m, "FTProvider");
    PoseFn pose = (PoseFn)(void *)GetProcAddress(m, "HSTestPose");
    ParseFn parse = (ParseFn)(void *)GetProcAddress(m, "HSTestParse");
    CHECK(get && ver && prov && pose && parse);
    if (failures)
        return 1;
    CHECK(ver() && prov() && *prov());

    /* FTGetData: TRUE, data ids count up, pose moves between calls, within range. */
    FreeTrackData a, b;
    CHECK(get(&a));
    Sleep(30);
    CHECK(get(&b));
    CHECK(b.dataID == a.dataID + 1);
    CHECK(a.x != b.x || a.yaw != b.yaw);
    CHECK(!get(NULL));

    /* Range at amplitude <= 2 (the test cfg uses 1): angles and millimetres. */
    for (int i = 0; i < 2000; i++) {
        FreeTrackData d;
        pose(7, i * 0.0137, (uint32_t)i, &d);
        CHECK(fabsf(d.yaw) <= 0.35f + 1e-4f && fabsf(d.pitch) <= 0.20f + 1e-4f && fabsf(d.roll) <= 0.08f + 1e-4f);
        CHECK(fabsf(d.x) <= 60.0f + 30.0f + 1e-3f && fabsf(d.y) <= 40.0f + 1e-3f && fabsf(d.z) <= 50.0f + 1e-3f);
        if (failures)
            break;
    }
    /* Deterministic for one (seed, t, call); different per seed; the alternate offset flips per call. */
    FreeTrackData p, q, r, s;
    pose(2, 1.25, 10, &p);
    pose(2, 1.25, 10, &q);
    CHECK(!memcmp(&p, &q, sizeof p));
    pose(3, 1.25, 10, &r);
    CHECK(p.yaw != r.yaw && p.x != r.x);
    pose(2, 1.25, 11, &s);
    CHECK(fabsf((s.x - p.x) - 60.0f) < 1e-3f && s.yaw == p.yaw);

    /* The parser refuses everything but the documented keys and ranges. */
    CHECK(parse("seed=4\n") == 0);
    CHECK(parse("# c\r\nseed = 4\r\namplitude=0.5\r\nrate=3\r\nalternate_mm=0\r\n") == 0);
    CHECK(parse("") != 0);
    CHECK(parse("amplitude=1\n") != 0);
    CHECK(parse("seed=0\n") != 0);
    CHECK(parse("seed=2.5\n") != 0);
    CHECK(parse("seed=4\nshake=1\n") != 0);
    CHECK(parse("seed=4\namplitude=3\n") != 0);
    CHECK(parse("seed=4\nrate=0\n") != 0);
    CHECK(parse("seed=4\nalternate_mm=61\n") != 0);
    CHECK(parse("seed=4x\n") != 0);
    CHECK(parse("seed\n") != 0);

    printf("accepted provider=%s\nfailures=%d\n", prov(), failures);
    return failures ? 1 : 0;
}
