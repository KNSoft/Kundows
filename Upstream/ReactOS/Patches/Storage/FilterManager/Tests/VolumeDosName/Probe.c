/* Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See LICENSE.txt. */
/* Read-only public ABI test. No CRT/startup dependency on the NT 5.2 guest. */
#include <windows.h>
#include <fltuser.h>

#define COUNT(a) ((DWORD)(sizeof(a) / sizeof((a)[0])))
#define SHORT_NAME HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)
#define ABSENT_NT  HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)
static DWORD cases, failed;

static void text(const char *s)
{
    DWORD n;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)lstrlenA(s), &n, NULL);
}

static void quoted(const WCHAR *s)
{
    static const char hex[] = "0123456789ABCDEF";
    char b[8] = {0};
    text("\"");
    for (; *s; ++s) {
        if (*s == '\\' || *s == '"') {
            b[0] = '\\'; b[1] = (char)*s; b[2] = 0;
        } else if (*s >= 32 && *s < 127) {
            b[0] = (char)*s; b[1] = 0;
        } else {
            b[0] = '\\'; b[1] = 'u';
            b[2] = hex[*s >> 12]; b[3] = hex[(*s >> 8) & 15];
            b[4] = hex[(*s >> 4) & 15]; b[5] = hex[*s & 15]; b[6] = 0;
        }
        text(b);
    }
    text("\"");
}

static void incomplete(const char *reason)
{
    text("INCOMPLETE "); text(reason); text("\r\n"); ExitProcess(2);
}

static void check(const char *label, const WCHAR *input, DWORD cch,
                  HRESULT expected, const WCHAR *name)
{
    WCHAR storage[MAX_PATH + 2], *out = storage + 1;
    char b[100];
    DWORD i, n;
    BOOL ok;
    HRESULT hr;
    if (cch > MAX_PATH) incomplete("case exceeds probe capacity");
    for (i = 0; i < COUNT(storage); ++i) storage[i] = 0x5a5a;
    hr = FilterGetDosName(input, out, cch);
    ok = hr == expected && storage[0] == 0x5a5a;
    text("CASE "); text(label); text(" in="); quoted(input);
    wsprintfA(b, " cch=%lu hr=%08lX", cch, (DWORD)hr); text(b);
    if (hr == S_OK) {
        for (n = 0; n < cch && out[n]; ++n) { }
        if (n < cch) {
            text(" name="); quoted(out);
            if (!name || lstrcmpW(name, out)) ok = FALSE;
        } else {
            text(" unterminated"); ok = FALSE;
        }
    }
    /* Bounds for all calls; on these observed failure paths even the offered
     * span stays untouched. Never inspect a failed output as a string. */
    for (i = SUCCEEDED(hr) ? cch : 0; i <= MAX_PATH; ++i)
        if (out[i] != 0x5a5a) ok = FALSE;
    ++cases;
    if (ok) text(" PASS\r\n");
    else { ++failed; text(" FAIL\r\n"); }
}

/* Require the intended DLL, not just a successful process exit. */
static void provider(void)
{
    WCHAR env[16], file[MAX_PATH], wanted[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"VDN_DLL", env, COUNT(env));
    BOOL local = n && n < COUNT(env) && !lstrcmpiW(env, L"local");
    if (n && !local && (n >= COUNT(env) || lstrcmpiW(env, L"system")))
        incomplete("VDN_DLL must be system or local");
    n = GetModuleFileNameW(GetModuleHandleW(L"fltlib.dll"), file, COUNT(file));
    if (!n || n >= COUNT(file)) incomplete("loaded DLL path unavailable");
    text("loaded="); quoted(file); text("\r\n");
    if (local) {
        n = GetModuleFileNameW(NULL, wanted, COUNT(wanted));
        if (!n || n >= COUNT(wanted)) incomplete("exe path unavailable");
        while (n && wanted[n - 1] != '\\') --n;
    } else {
        n = GetSystemDirectoryW(wanted, COUNT(wanted));
        if (!n || n + 1 >= COUNT(wanted)) incomplete("system directory unavailable");
        wanted[n++] = L'\\';
    }
    if (!n || n > COUNT(wanted) - COUNT(L"fltlib.dll")) incomplete("DLL path too long");
    lstrcpyW(wanted + n, L"fltlib.dll");
    if (lstrcmpiW(file, wanted)) incomplete("wrong DLL path");
}

/* Independent witness for a normal disk: actual system root, current DOS
 * symbolic link, and the mount manager's first path for its GUID. */
static void disk(void)
{
    WCHAR dir[MAX_PATH], root[] = L"?:\\", letter[] = L"?:", guid[50], ntGuid[50];
    WCHAR dev[MAX_PATH], paths[MAX_PATH], expected[3], unknown[50], scratch[MAX_PATH];
    DWORD i, n, used, error;
    HANDLE h;
    n = GetWindowsDirectoryW(dir, COUNT(dir));
    if (n < 3 || n >= COUNT(dir) || dir[1] != ':' || dir[2] != '\\')
        incomplete("no system drive root");
    letter[0] = root[0] = dir[0];
    if (!QueryDosDeviceW(letter, dev, COUNT(dev)) ||
        !GetVolumeNameForVolumeMountPointW(root, guid, COUNT(guid)) ||
        !GetVolumePathNamesForVolumeNameW(guid, paths, COUNT(paths), &used))
        incomplete("cannot identify disk / GUID / paths");
    if (lstrlenW(guid) != 49 || used < 4 || used > COUNT(paths) ||
        paths[1] != ':' || paths[2] != '\\' || paths[3])
        incomplete("fixture needs a real drive-letter mapping");
    expected[0] = paths[0]; expected[1] = ':'; expected[2] = 0;
    text("DISK root="); quoted(root); text(" target="); quoted(dev);
    text(" guid="); quoted(guid); text(" first-path="); quoted(paths); text("\r\n");

    check("root", root, MAX_PATH, S_OK, expected);
    check("root-noslash", letter, 3, S_OK, expected);
    check("short", root, 2, SHORT_NAME, NULL);
    check("short-one", root, 1, SHORT_NAME, NULL);
    check("short-zero", root, 0, SHORT_NAME, NULL);
    check("exact", root, 3, S_OK, expected);
    check("win32-guid", guid, 3, S_OK, expected);
    lstrcpyW(ntGuid, guid); ntGuid[1] = '?'; ntGuid[48] = 0;
    check("nt-guid", ntGuid, 3, S_OK, expected);
    check("nt-device", dev, 3, S_OK, expected);
    n = (DWORD)lstrlenW(dev);
    if (n > COUNT(dev) - 2) incomplete("device name too long for trailing slash");
    dev[n] = L'\\'; dev[n + 1] = 0;
    check("nt-device-slash", dev, 3, S_OK, expected);

    /* Derive a well-formed negative key and verify the DOS link does not
     * exist. A missing link is not the same as a known volume with no paths. */
    lstrcpyW(unknown, ntGuid);
    for (i = 0; i < 16; ++i) {
        unknown[11] = L"0123456789abcdef"[i];
        if (!QueryDosDeviceW(unknown + 4, scratch, COUNT(scratch))) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND) incomplete("absent GUID lookup ambiguous");
            break;
        }
    }
    if (i == 16) incomplete("could not establish absent GUID");
    check("absent-nt-guid", unknown, MAX_PATH, ABSENT_NT, NULL);
    unknown[1] = L'\\';
    check("absent-win32-guid", unknown, MAX_PATH, HRESULT_FROM_WIN32(ERROR_INVALID_NAME), NULL);

    /* No disk number even for the negative control. Check the unique leaf
     * with a zero-access OPEN_EXISTING before offering it as an NT name. */
    lstrcpyW(scratch, L"\\Device\\KundowsVDN-"); lstrcatW(scratch, unknown + 10);
    lstrcpyW(dir, L"\\\\?\\GLOBALROOT"); lstrcatW(dir, scratch);
    h = CreateFileW(dir, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); incomplete("negative device exists"); }
    error = GetLastError();
    if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
        incomplete("negative device lookup ambiguous");
    check("absent-device", scratch, MAX_PATH, ABSENT_NT, NULL);
    lstrcpyW(dir, root); lstrcatW(dir, L"KundowsVDN-"); lstrcatW(dir, unknown + 10);
    if (GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES) incomplete("negative directory exists");
    error = GetLastError();
    if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
        incomplete("negative directory lookup ambiguous");
    check("absent-directory", dir, MAX_PATH, ABSENT_NT, NULL);
    check("empty-input", L"", MAX_PATH, HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME), NULL);
}

/* Opt in on an already provisioned topology. Never create a mount point for
 * coverage. The source-bound fixture always tests the folder-only case. */
static void inventory(void)
{
    WCHAR vol[50], paths[MAX_PATH], expected[MAX_PATH];
    DWORD used, n, seen = 0, end;
    BOOL empty = FALSE, folder = FALSE;
    HANDLE find = FindFirstVolumeW(vol, COUNT(vol));
    if (find == INVALID_HANDLE_VALUE) incomplete("volume inventory unavailable");
    do {
        if (++seen > 4096) incomplete("unstable volume inventory");
        if (!GetVolumePathNamesForVolumeNameW(vol, paths, COUNT(paths), &used)) continue;
        if (!used || used > COUNT(paths)) incomplete("invalid path list size");
        if (!paths[0] && !empty) {
            check("no-path", vol, 1, S_OK, L"");
            check("no-path-zero", vol, 0, SHORT_NAME, NULL);
            empty = TRUE;
        } else if (paths[0] && !folder) {
            n = (DWORD)lstrlenW(paths);
            if (n > 3 && paths[n - 1] == L'\\') {
                lstrcpyW(expected, paths); expected[n - 1] = 0;
                check("folder-only-guid", vol, n, S_OK, expected);
                check("folder-only-path", paths, n, S_OK, expected);
                folder = TRUE;
            }
        }
    } while (FindNextVolumeW(find, vol, COUNT(vol)));
    end = GetLastError();
    if (!FindVolumeClose(find) || end != ERROR_NO_MORE_FILES) incomplete("incomplete volume inventory");
    if (!empty) text("OPTIONAL no unlettered/unmounted-path disk sampled\r\n");
    if (!folder) text("OPTIONAL no folder-only mount sampled\r\n");
}

void __cdecl entry(void)
{
    char b[100]; WCHAR scan[4];
    DWORD n;
    SetErrorMode(SEM_FAILCRITICALERRORS);
    wsprintfA(b, "VolumeDosName v1 %lu-bit\r\n", (DWORD)(8 * sizeof(void *))); text(b);
    provider();
    disk();
    n = GetEnvironmentVariableW(L"VDN_SCAN", scan, COUNT(scan));
    if (n) {
        if (n != 1 || scan[0] != '1') incomplete("VDN_SCAN must be unset or 1");
        inventory();
    }
    wsprintfA(b, "SUMMARY cases=%lu failures=%lu\r\n", cases, failed); text(b);
    ExitProcess(failed ? 1 : 0);
}
