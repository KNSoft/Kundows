/* Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See LICENSE.txt. */
/* Host only. Compile the candidate, substituting just the two volume lookups;
 * no hooks in the product and no mounted-folder setup on the host. */
#include <windows.h>
#include <fltuser.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static const WCHAR guid[] = L"\\\\?\\Volume{fcf9dd27-72c5-4dba-aaca-96b446e82106}\\";
static const WCHAR mounted[] = L"V:\\test\\\x6771\\";
static const WCHAR paths[] = L"V:\\test\\\x6771\\\0V:\\another name\\\0";
static const WCHAR alias[] = L"V:\\\0V:\\test\\\x6771\\\0";

static PCWSTR point[2], list;
static DWORD errors[2], listSize, listError, names, lists, cases;

static BOOL WINAPI get_guid(PCWSTR path, PWSTR out, DWORD cap)
{
    DWORD i = names++;
    CHECK(i < 2 && point[i] && !_wcsicmp(point[i], path));
    if (errors[i]) { SetLastError(errors[i]); return FALSE; }
    CHECK(cap >= ARRAYSIZE(guid));
    wcscpy_s(out, cap, guid);
    return TRUE;
}

static BOOL WINAPI get_paths(PCWSTR key, PWSTR out, DWORD cap, PDWORD used)
{
    CHECK(lists++ == 0 && !wcscmp(key, guid));
    if (listError) {
        /* The documented MORE_DATA response can include a partial path. */
        CHECK(cap >= 4); wcscpy_s(out, cap, L"V:\\");
        *used = cap + 30; SetLastError(listError); return FALSE;
    }
    CHECK(list && listSize <= cap);
    memcpy(out, list, listSize * sizeof(WCHAR)); *used = listSize;
    return TRUE;
}

#define GetVolumeNameForVolumeMountPointW get_guid
#define GetVolumePathNamesForVolumeNameW get_paths
#ifndef UNICODE_NULL
#define UNICODE_NULL L'\0'
#endif
#include "volume.c"

static void one(PCWSTR in, DWORD cch, HRESULT expected, PCWSTR value)
{
    WCHAR guard[MAX_PATH + 2];
    DWORD i;
    HRESULT hr;
    names = lists = 0;
    CHECK(cch <= MAX_PATH);
    for (i = 0; i < ARRAYSIZE(guard); ++i) guard[i] = 0x5a5a;
    hr = FilterGetDosName(in, guard + 1, cch);
    CHECK(hr == expected && guard[0] == 0x5a5a);
    if (value) {
        size_t len = wcslen(value);
        CHECK(len < cch && !memcmp(guard + 1, value, (len + 1) * sizeof(WCHAR)));
    }
    for (i = value ? cch + 1 : 1; i < ARRAYSIZE(guard); ++i) CHECK(guard[i] == 0x5a5a);
    CHECK(names == (point[1] ? 2u : 1u) && lists == (errors[names - 1] ? 0u : 1u));
    ++cases;
}

int main(void)
{
    const WCHAR *nt = L"\\Device\\FixturePartition";
    DWORD exact = (DWORD)wcslen(mounted); /* remove slash, include NUL */
    point[0] = mounted;
    list = paths; listSize = ARRAYSIZE(paths);
    one(L"V:\\test\\\x6771", exact, S_OK, L"V:\\test\\\x6771");
    one(mounted, exact - 1, HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER), NULL);
    list = alias; listSize = ARRAYSIZE(alias);
    one(mounted, 3, S_OK, L"V:"); /* mount directory input, letter has priority */
    point[0] = L"\\Device\\FixturePartition\\";
    point[1] = L"\\\\?\\GLOBALROOT\\Device\\FixturePartition\\";
    errors[0] = ERROR_PATH_NOT_FOUND;
    list = L""; listSize = 1;
    one(nt, 1, S_OK, L"");
    one(nt, 0, HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER), NULL);
    listError = ERROR_MORE_DATA;
    one(nt, MAX_PATH, HRESULT_FROM_WIN32(ERROR_MORE_DATA), NULL);
    listError = 0;
    errors[1] = ERROR_NOT_A_REPARSE_POINT;
    one(nt, 3, HRESULT_FROM_WIN32(ERROR_INVALID_NAME), NULL);
    errors[1] = ERROR_INVALID_FUNCTION;
    one(nt, 3, HRESULT_FROM_WIN32(ERROR_INVALID_NAME), NULL);
    errors[1] = ERROR_PATH_NOT_FOUND;
    one(nt, 0, HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND), NULL); /* name failure precedes sizing */
    errors[1] = ERROR_ACCESS_DENIED;
    one(nt, 3, E_ACCESSDENIED, NULL);
    printf("PASS VolumeDosName fixture %u-bit cases=%lu\n", (unsigned)(8 * sizeof(void *)), cases);
    return 0;
}
