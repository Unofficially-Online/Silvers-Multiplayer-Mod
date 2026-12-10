/* Periodic save, kept C part: the save folder's volume (its root, free bytes and the drive's seek penalty).
 * It stays C while the core has no such Windows call (CORE-REQUESTS.md "session lane,
 * session/periodic_save"). The C module includes this file at its old spot; with the module in Rust
 * periodic_save/c_kept.h includes it and the code reaches the Rust state by its C names. */

static int psave_gzip_volume(const WCHAR *folder) {
    if (psave_gzip_volume_test >= 0) {
        return psave_gzip_volume_test;
    }
    WCHAR root[MAX_PATH], device[MAX_PATH];
    ULARGE_INTEGER avail;
    if (!GetVolumePathNameW(folder, root, MAX_PATH) || !GetDiskFreeSpaceExW(folder, &avail, NULL, NULL) ||
        avail.QuadPart < PSAVE_GZIP_FREE) {
        return 0;
    }
    size_t n = wcslen(root);
    if (n < 2 || root[1] != L':') {
        return 0; /* a drive letter only (a mounted folder or a share: the level) */
    }
    _snwprintf(device, MAX_PATH, L"\\\\.\\%c:", root[0]);
    HANDLE h = CreateFileW(device, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    STORAGE_PROPERTY_QUERY q;
    memset(&q, 0, sizeof(q));
    q.PropertyId = StorageDeviceSeekPenaltyProperty;
    q.QueryType = PropertyStandardQuery;
    DEVICE_SEEK_PENALTY_DESCRIPTOR d;
    memset(&d, 0, sizeof(d));
    DWORD got = 0;
    const BOOL ok =
            DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), &d, sizeof(d), &got, NULL);
    CloseHandle(h);
    return ok && got >= sizeof(d) && !d.IncursSeekPenalty;
}
