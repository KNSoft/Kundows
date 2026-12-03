/*
 * Copyright (c) 2026 Kundows contributors
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
/* Read-only, named public FltLib calls. Build.cmd targets the NT 5.2 loader. */
#include <windows.h>
#include <fltuser.h>
#include <stdarg.h>
#include <stddef.h>

#define END_OF_LIST HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS)
#define NEED_SPACE  HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)
#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))
#define OFFSET(t, f) ((DWORD)offsetof(t, f))
#define ROW_LIMIT 4096

typedef enum {
    FiltersStandard, FiltersFull, FiltersBasic, VolumesStandard, VolumesBasic,
    InstancesOfFilter, InstancesOfVolume
} KIND;

static const char *const kinds[] = {
    "filters.standard", "filters.full", "filters.aggregate-basic", "volumes.standard", "volumes.basic",
    "instances.of-filter.full", "instances.of-volume.full"
};
static DWORD failures, incomplete;
static union { ULONG alignment; BYTE data[128 * 1024]; } io;
/* Every string length in these public record formats is a USHORT in bytes. */
typedef WCHAR TEXT[1 + 0xffff / sizeof(WCHAR)];
static TEXT name, altitude, volume, instance;
static TEXT chosenFilter, reportedEmpty, keyFilter, keyVolume, keyInstance;
static BOOL chosenHasInstance, filtersOnly;
static WCHAR drive[] = L"?:\\";

static void emit(const char *s)
{
    DWORD wrote;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)lstrlenA(s), &wrote, NULL);
}

/* Format arguments are numbers and short internal labels only. */
static void msg(const char *fmt, ...)
{
    char line[1024];
    va_list args;
    va_start(args, fmt);
    wvsprintfA(line, fmt, args);
    va_end(args);
    emit(line);
}

/* Logs are ASCII even on a guest with a different console code page. Only
 * presentation is clipped; checks and subsequent API calls use the full name. */
static void quoted(const WCHAR *s)
{
    static const char hex[] = "0123456789ABCDEF";
    char line[6 * 160 + 8], *p = line;
    unsigned i;
    *p++ = '"';
    for (i = 0; i < 160 && s[i]; ++i) {
        unsigned c = s[i];
        if (c >= 32 && c < 127 && c != '"' && c != '\\') {
            *p++ = (char)c;
        } else if (c == '"' || c == '\\') {
            *p++ = '\\'; *p++ = (char)c;
        } else {
            *p++ = '\\'; *p++ = 'u';
            *p++ = hex[c >> 12]; *p++ = hex[(c >> 8) & 15];
            *p++ = hex[(c >> 4) & 15]; *p++ = hex[c & 15];
        }
    }
    if (s[i]) { *p++ = '.'; *p++ = '.'; *p++ = '.'; }
    *p++ = '"'; *p = 0;
    emit(line);
}

static void fail(const char *reason) { ++failures; msg("FAIL %s\r\n", reason); }
static void skip(const char *reason) { ++incomplete; msg("INCOMPLETE %s\r\n", reason); }

static void optional_class(const char *reason)
{
    if (filtersOnly) msg("LIMIT %s\r\n", reason);
    else skip(reason);
}

static FILTER_INFORMATION_CLASS filter_class(KIND k)
{
    return k == FiltersFull ? FilterFullInformation :
           k == FiltersBasic ? FilterAggregateBasicInformation : FilterAggregateStandardInformation;
}

static const char *handle_kind(HANDLE h)
{
    return h == INVALID_HANDLE_VALUE ? "invalid" : h == NULL ? "null" : "live";
}

static void first_handle(HRESULT hr, HANDLE h)
{
    if (FAILED(hr) && h != INVALID_HANDLE_VALUE)
        fail("failed handle-producing call must return INVALID_HANDLE_VALUE");
    if (SUCCEEDED(hr) && (!h || h == INVALID_HANDLE_VALUE))
        fail("successful handle-producing call must return a handle");
}

static void result_hr(const char *api, HRESULT hr)
{
    msg("%s hr=%08lX\r\n", api, (DWORD)hr);
    if (hr == E_ACCESSDENIED)
        skip("access denied; record token and repeat with an authorized guest account");
    else if (hr != S_OK)
        fail(api);
}

static BOOL gone(HRESULT hr)
{
    return hr == ERROR_FLT_FILTER_NOT_FOUND || hr == ERROR_FLT_VOLUME_NOT_FOUND ||
           hr == ERROR_FLT_INSTANCE_NOT_FOUND || hr == ERROR_FLT_DELETING_OBJECT;
}

/* Read a counted UTF-16 field relative to THIS record, never past its next
 * record or the returned byte count. No NUL or trailing padding is assumed. */
static BOOL text_at(const BYTE *p, DWORD size, DWORD prefix, DWORD off, DWORD len, WCHAR *dst)
{
    DWORD i;
    if ((len & 1) || (len && ((off & 1) || off < prefix || off > size || len > size - off)))
        return FALSE;
    for (i = 0; i < len; i += 2) {
        WCHAR c = (WCHAR)(p[off + i] | (p[off + i + 1] << 8));
        if (!c) return FALSE;
        *dst++ = c;
    }
    *dst = 0;
    return TRUE;
}

static void dos_name(const WCHAR *input, BOOL required)
{
    WCHAR buf[MAX_PATH + 1];
    DWORD i;
    HRESULT hr;
    for (i = 0; i < COUNT_OF(buf); ++i) buf[i] = 0xffff;
    hr = FilterGetDosName(input, buf, COUNT_OF(buf)); /* WCHARs, not bytes */
    emit("FilterGetDosName input="); quoted(input); msg(" hr=%08lX", (DWORD)hr);
    if (hr == S_OK) {
        for (i = 0; i < COUNT_OF(buf) && buf[i]; ++i) { }
        if (i == COUNT_OF(buf) || (required && i == 0)) {
            emit("\r\n"); fail("missing DOS name/terminator"); return;
        }
        emit(" name="); quoted(buf);
    }
    emit("\r\n");
    /* Network/pseudo volumes need not have a DOS mapping. */
    if (hr != S_OK && (required || hr == E_NOTIMPL)) result_hr("FilterGetDosName", hr);
}

static BOOL rows(KIND k, DWORD bytes, const WCHAR *scope, BOOL query, DWORD *count)
{
    const BYTE *p = io.data;
    while (bytes) {
        DWORD next = 0, size, prefix, attached = 0, frame = 0;
        BOOL mini = TRUE;
        if (k != VolumesBasic) {
            if (bytes < sizeof(ULONG)) return FALSE;
            next = *(const ULONG UNALIGNED *)p;
            if (next && next >= bytes) return FALSE;
        }
        size = next ? next : bytes;
        if (++*count > ROW_LIMIT) { skip("row limit; rerun on a quiet fixture"); return TRUE; }
        if (query && (next || *count != 1)) return FALSE;

        if (k == FiltersFull) {
            const FILTER_FULL_INFORMATION UNALIGNED *r = (const void *)p;
            prefix = OFFSET(FILTER_FULL_INFORMATION, FilterNameBuffer);
            if (size < prefix || !text_at(p, size, prefix, prefix, r->FilterNameLength, name))
                return FALSE;
            attached = r->NumberOfInstances; frame = r->FrameID;
        } else if (k == FiltersBasic) {
            const FILTER_AGGREGATE_BASIC_INFORMATION UNALIGNED *r = (const void *)p;
            if (size < OFFSET(FILTER_AGGREGATE_BASIC_INFORMATION, Type)) return FALSE;
            switch (r->Flags & (FLTFL_AGGREGATE_INFO_IS_MINIFILTER | FLTFL_AGGREGATE_INFO_IS_LEGACYFILTER)) {
            case FLTFL_AGGREGATE_INFO_IS_MINIFILTER:
                prefix = OFFSET(FILTER_AGGREGATE_BASIC_INFORMATION, Type.MiniFilter) + sizeof(r->Type.MiniFilter);
                if (size < prefix ||
                    !text_at(p, size, prefix, r->Type.MiniFilter.FilterNameBufferOffset, r->Type.MiniFilter.FilterNameLength, name) ||
                    !text_at(p, size, prefix, r->Type.MiniFilter.FilterAltitudeBufferOffset, r->Type.MiniFilter.FilterAltitudeLength, altitude))
                    return FALSE;
                attached = r->Type.MiniFilter.NumberOfInstances; frame = r->Type.MiniFilter.FrameID;
                break;
            case FLTFL_AGGREGATE_INFO_IS_LEGACYFILTER:
                prefix = OFFSET(FILTER_AGGREGATE_BASIC_INFORMATION, Type.LegacyFilter) + sizeof(r->Type.LegacyFilter);
                if (size < prefix ||
                    !text_at(p, size, prefix, r->Type.LegacyFilter.FilterNameBufferOffset, r->Type.LegacyFilter.FilterNameLength, name))
                    return FALSE;
                altitude[0] = 0; mini = FALSE;
                break;
            default: return FALSE;
            }
        } else if (k == FiltersStandard) {
            const FILTER_AGGREGATE_STANDARD_INFORMATION UNALIGNED *r = (const void *)p;
            if (size < OFFSET(FILTER_AGGREGATE_STANDARD_INFORMATION, Type)) return FALSE;
            switch (r->Flags & (FLTFL_ASI_IS_MINIFILTER | FLTFL_ASI_IS_LEGACYFILTER)) {
            case FLTFL_ASI_IS_MINIFILTER:
                prefix = OFFSET(FILTER_AGGREGATE_STANDARD_INFORMATION, Type.MiniFilter) + sizeof(r->Type.MiniFilter);
                if (size < prefix ||
                    !text_at(p, size, prefix, r->Type.MiniFilter.FilterNameBufferOffset, r->Type.MiniFilter.FilterNameLength, name) ||
                    !text_at(p, size, prefix, r->Type.MiniFilter.FilterAltitudeBufferOffset, r->Type.MiniFilter.FilterAltitudeLength, altitude))
                    return FALSE;
                attached = r->Type.MiniFilter.NumberOfInstances; frame = r->Type.MiniFilter.FrameID;
                break;
            case FLTFL_ASI_IS_LEGACYFILTER:
                prefix = OFFSET(FILTER_AGGREGATE_STANDARD_INFORMATION, Type.LegacyFilter) + sizeof(r->Type.LegacyFilter);
                if (size < prefix ||
                    !text_at(p, size, prefix, r->Type.LegacyFilter.FilterNameBufferOffset, r->Type.LegacyFilter.FilterNameLength, name) ||
                    !text_at(p, size, prefix, r->Type.LegacyFilter.FilterAltitudeBufferOffset, r->Type.LegacyFilter.FilterAltitudeLength, altitude))
                    return FALSE;
                mini = FALSE;
                break;
            default: return FALSE;
            }
        } else if (k == VolumesStandard || k == VolumesBasic) {
            if (k == VolumesStandard) {
                const FILTER_VOLUME_STANDARD_INFORMATION UNALIGNED *r = (const void *)p;
                prefix = OFFSET(FILTER_VOLUME_STANDARD_INFORMATION, FilterVolumeName);
                if (size < prefix || !text_at(p, size, prefix, prefix, r->FilterVolumeNameLength, volume))
                    return FALSE;
                msg("  fs=%lu flags=%08lX frame=%lu", (DWORD)r->FileSystemType, r->Flags, r->FrameID);
            } else {
                const FILTER_VOLUME_BASIC_INFORMATION UNALIGNED *r = (const void *)p;
                prefix = OFFSET(FILTER_VOLUME_BASIC_INFORMATION, FilterVolumeName);
                if (size < prefix || !text_at(p, size, prefix, prefix, r->FilterVolumeNameLength, volume))
                    return FALSE;
            }
            emit(" volume="); quoted(volume); emit("\r\n");
            if (k == VolumesStandard && volume[0]) dos_name(volume, FALSE);
        } else {
            const INSTANCE_FULL_INFORMATION UNALIGNED *r = (const void *)p;
            prefix = sizeof(*r);
            if (size < prefix ||
                !text_at(p, size, prefix, r->InstanceNameBufferOffset, r->InstanceNameLength, instance) ||
                !text_at(p, size, prefix, r->AltitudeBufferOffset, r->AltitudeLength, altitude) ||
                !text_at(p, size, prefix, r->VolumeNameBufferOffset, r->VolumeNameLength, volume) ||
                !text_at(p, size, prefix, r->FilterNameBufferOffset, r->FilterNameLength, name))
                return FALSE;
            emit("  filter="); quoted(name); emit(" volume="); quoted(volume);
            emit(" instance="); quoted(instance); emit(" altitude="); quoted(altitude); emit("\r\n");
            if ((k == InstancesOfFilter && lstrcmpiW(scope, name)) ||
                (k == InstancesOfVolume && scope == keyVolume && lstrcmpiW(scope, volume)))
                return FALSE;
            if (query && (lstrcmpiW(keyFilter, name) || lstrcmpiW(keyVolume, volume) ||
                          lstrcmpiW(keyInstance, instance))) return FALSE;
            if (!query && !keyInstance[0] && name[0] && volume[0] && instance[0]) {
                lstrcpyW(keyFilter, name); lstrcpyW(keyVolume, volume); lstrcpyW(keyInstance, instance);
            }
        }
        if (k == FiltersFull || k == FiltersStandard || k == FiltersBasic) {
            if (!name[0] || (query && (!mini || lstrcmpiW(chosenFilter, name)))) return FALSE;
            emit("  filter="); quoted(name);
            if (mini) msg(" attached=%lu frame=%lu", attached, frame);
            else emit(" legacy");
            if (k != FiltersFull) { emit(" altitude="); quoted(altitude); }
            emit("\r\n");
            if (!query && mini && (!chosenFilter[0] || (!chosenHasInstance && attached))) {
                lstrcpyW(chosenFilter, name); chosenHasInstance = attached != 0;
            }
            if (!query && mini && !reportedEmpty[0] && !attached) lstrcpyW(reportedEmpty, name);
        }
        if (!next) return TRUE;
        p += next; bytes -= next;
    }
    return FALSE;
}

/* The SDK uses different enum types for the three information families. */
static HRESULT find(KIND k, const WCHAR *scope, BOOL first, HANDLE *h, DWORD cap, DWORD *bytes)
{
    if (k == FiltersFull || k == FiltersStandard || k == FiltersBasic) {
        FILTER_INFORMATION_CLASS c = filter_class(k);
        if (first) return FilterFindFirst(c, io.data, cap, bytes, h);
        return FilterFindNext(*h, c, io.data, cap, bytes);
    }
    if (k == VolumesBasic || k == VolumesStandard) {
        FILTER_VOLUME_INFORMATION_CLASS c = k == VolumesBasic ? FilterVolumeBasicInformation : FilterVolumeStandardInformation;
        if (first) return FilterVolumeFindFirst(c, io.data, cap, bytes, h);
        return FilterVolumeFindNext(*h, c, io.data, cap, bytes);
    }
    if (k == InstancesOfFilter) {
        if (first) return FilterInstanceFindFirst(scope, InstanceFullInformation, io.data, cap, bytes, h);
        return FilterInstanceFindNext(*h, InstanceFullInformation, io.data, cap, bytes);
    }
    if (first) return FilterVolumeInstanceFindFirst(scope, InstanceFullInformation, io.data, cap, bytes, h);
    return FilterVolumeInstanceFindNext(*h, InstanceFullInformation, io.data, cap, bytes);
}

static HRESULT close_find(KIND k, HANDLE h)
{
    if (k == FiltersFull || k == FiltersStandard || k == FiltersBasic) return FilterFindClose(h);
    if (k == VolumesBasic || k == VolumesStandard) return FilterVolumeFindClose(h);
    if (k == InstancesOfFilter) return FilterInstanceFindClose(h);
    return FilterVolumeInstanceFindClose(h);
}

static void scan(KIND k, const WCHAR *scope)
{
    HANDLE h = NULL;
    DWORD cap = sizeof(ULONG), count = 0, calls = 0;
    BOOL first = TRUE, acquired = FALSE;
    msg("SCAN %s", kinds[k]);
    if (scope) { emit(" scope="); quoted(scope); }
    emit("\r\n");
    for (;;) {
        DWORD bytes = 0;
        HRESULT hr;
        if (++calls > ROW_LIMIT + 8) { skip("enumeration did not terminate within probe limit"); break; }
        if (first) h = NULL; /* distinguish INVALID_HANDLE_VALUE from an untouched output */
        hr = find(k, scope, first, &h, cap, &bytes);
        msg("  %s hr=%08lX offered=%lu bytes=%lu handle=%s\r\n",
            first ? "First" : "Next", (DWORD)hr, cap, bytes, handle_kind(h));
        if (first) {
            first_handle(hr, h);
            acquired = SUCCEEDED(hr) && h && h != INVALID_HANDLE_VALUE;
        }
        if (hr == NEED_SPACE) {
            if (bytes <= cap) { fail("buffer-size reply did not grow"); break; }
            if (bytes > sizeof(io.data)) { skip("record exceeds probe capacity"); break; }
            cap = bytes;
            continue;
        }
        if (hr == END_OF_LIST) {
            msg("  END %s records=%lu\r\n", first ? "empty" : "exhausted", count); break;
        }
        if (first && (k == FiltersStandard || k == VolumesStandard) && hr == E_INVALIDARG) {
            optional_class("standard class unavailable; see full/basic baseline scan"); break;
        }
        if (first && k == FiltersBasic && hr == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)) {
            optional_class("aggregate enumeration unavailable; see full baseline scan"); break;
        }
        if (first && scope && gone(hr)) { skip("enumerated object disappeared or is no longer attached"); break; }
        if (hr != S_OK) { result_hr(kinds[k], hr); break; }
        if (!acquired) break;
        if (!bytes || bytes > cap || !rows(k, bytes, scope, FALSE, &count)) {
            fail("successful enumeration: bad byte count, record bounds or identity"); break;
        }
        if (count > ROW_LIMIT) break;
        /* Size the first Next independently of First. When it reports a short
         * buffer, retry Next on THIS handle; do not restart the search. */
        cap = first ? sizeof(ULONG) : sizeof(io.data);
        first = FALSE;
    }
    if (acquired) result_hr("  FindClose", close_find(k, h));
}

static void query(KIND k)
{
    BOOL byInstance = k == InstancesOfFilter;
    HANDLE h = NULL;
    HRESULT hr;
    DWORD bytes, count = 0, retries = 0, cap = sizeof(ULONG);
    const char *api = byInstance ? "FilterInstanceGetInformation" : "FilterGetInformation";
    if (byInstance) hr = FilterInstanceCreate(keyFilter, keyVolume, keyInstance, &h);
    else hr = FilterCreate(chosenFilter, &h);
    msg("%s hr=%08lX handle=%s\r\n", byInstance ? "FilterInstanceCreate" : "FilterCreate", (DWORD)hr, handle_kind(h));
    first_handle(hr, h);
    if (gone(hr)) { skip("object no longer present for query"); return; }
    if (FAILED(hr)) { result_hr("open enumerated object", hr); return; }
    if (!h || h == INVALID_HANDLE_VALUE) return;
    if (hr != S_OK) fail("unexpected successful Create status");
    for (;;) {
        bytes = 0;
        hr = byInstance ? FilterInstanceGetInformation(h, InstanceFullInformation, io.data, cap, &bytes)
                        : FilterGetInformation(h, filter_class(k), io.data, cap, &bytes);
        msg("%s class=%s hr=%08lX offered=%lu bytes=%lu\r\n", api, kinds[k], (DWORD)hr, cap, bytes);
        if (hr != NEED_SPACE) break;
        if (bytes <= cap) { fail("query size did not grow"); break; }
        if (bytes > sizeof(io.data)) { skip("query exceeds probe capacity"); break; }
        if (++retries > 8) { skip("query size did not settle"); break; }
        cap = bytes; /* allow object size to change between calls */
    }
    if (hr == S_OK) {
        if (!bytes || bytes > cap ||
            !rows(k, bytes, keyFilter, TRUE, &count) || count != 1)
            fail("GetInformation did not describe the opened object");
    } else if (gone(hr)) skip("object disappeared during GetInformation");
    else if (k == FiltersStandard && hr == E_INVALIDARG) optional_class("standard named-filter query unavailable");
    else if (hr != NEED_SPACE) result_hr(api, hr);
    result_hr(byInstance ? "FilterInstanceClose" : "FilterClose", byInstance ? FilterInstanceClose(h) : FilterClose(h));
}

static void check_missing_name(const WCHAR *test, const char *label, HRESULT expected)
{
    HANDLE h = NULL;
    HRESULT hr = FilterCreate(test, &h);
    msg("FilterCreate(%s) hr=%08lX handle=%s\r\n", label, (DWORD)hr, handle_kind(h));
    first_handle(hr, h);
    if (SUCCEEDED(hr) && h && h != INVALID_HANDLE_VALUE) {
        result_hr("FilterClose", FilterClose(h));
        if (expected == ERROR_FLT_FILTER_NOT_FOUND) skip("absent filter name is in use");
        else fail("opened an overlong filter name");
    } else if (hr != expected) result_hr(label, hr);
}

static void missing_names(void)
{
    /* Public, read-only named lookups on ordinary NUL-terminated strings. */
    WCHAR boundary[FILTER_NAME_MAX_CHARS + 2];
    DWORD i;
    HANDLE h = NULL;
    HRESULT hr;
    check_missing_name(L"KundowsProbeAbsent_63C975F4D3F74A31", "absent", ERROR_FLT_FILTER_NOT_FOUND);
    lstrcpynW(boundary, L"KundowsProbeAbsent_", COUNT_OF(boundary));
    for (i = (DWORD)lstrlenW(boundary); i < FILTER_NAME_MAX_CHARS; ++i) boundary[i] = L'X';
    boundary[i] = 0;
    check_missing_name(boundary, "255 chars", ERROR_FLT_FILTER_NOT_FOUND);
    boundary[i++] = L'X'; boundary[i] = 0;
    check_missing_name(boundary, "256 chars", E_INVALIDARG);

    if (filtersOnly) return;
    hr = FilterConnectCommunicationPort(L"\\KundowsProbeAbsent_63C975F4D3F74A31", 0, NULL, 0, NULL, &h);
    msg("FilterConnectCommunicationPort(absent) hr=%08lX handle=%s\r\n", (DWORD)hr, handle_kind(h));
    first_handle(hr, h);
    if (SUCCEEDED(hr) && h && h != INVALID_HANDLE_VALUE) {
        if (!CloseHandle(h)) fail("CloseHandle(port)");
        skip("absent port name is in use");
    } else if (hr != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
        result_hr("expected file-not-found on the absent port", hr);
}

/* After API warmup the process owns no search/named handles. Neither empty
 * nor short First, nor failed named bind, may leak a handle per attempt. */
static void check_handle_count(void)
{
    DWORD before, after, i, bytes;
    if (!GetProcessHandleCount(GetCurrentProcess(), &before)) { skip("no process handle count"); return; }
    for (i = 0; i < 16; ++i) {
        HANDLE h = NULL;
        HRESULT hr = FilterFindFirst(FilterFullInformation, io.data, sizeof(ULONG), &bytes, &h);
        first_handle(hr, h);
        if (SUCCEEDED(hr) && h && h != INVALID_HANDLE_VALUE) result_hr("FilterFindClose", FilterFindClose(h));
        if (hr != NEED_SPACE && hr != END_OF_LIST) { result_hr("repeat short First", hr); break; }
        h = NULL;
        hr = FilterCreate(L"KundowsProbeAbsent_63C975F4D3F74A31", &h);
        first_handle(hr, h);
        if (SUCCEEDED(hr) && h && h != INVALID_HANDLE_VALUE) result_hr("FilterClose", FilterClose(h));
        if (hr != ERROR_FLT_FILTER_NOT_FOUND) { result_hr("repeat absent bind", hr); break; }
    }
    if (!GetProcessHandleCount(GetCurrentProcess(), &after)) { skip("no final process handle count"); return; }
    msg("ownership loops=%lu before=%lu after=%lu\r\n", i, before, after);
    if (before != after) fail("process handle count changed across repeated failed lookups");
}

/* Compare identity, not just the number of rows: a small Next must not
 * consume a record. Use a second search as the witness on a quiet fixture. */
static BOOL sample_full_name(DWORD bytes, DWORD cap, WCHAR *dst)
{
    const FILTER_FULL_INFORMATION *r = (const void *)io.data;
    DWORD prefix = OFFSET(FILTER_FULL_INFORMATION, FilterNameBuffer);
    if (bytes > cap || bytes < prefix || r->NextEntryOffset || !r->FilterNameLength ||
        !text_at(io.data, bytes, prefix, prefix, r->FilterNameLength, dst)) {
        fail("expected one valid full record in the cursor comparison");
        return FALSE;
    }
    return TRUE;
}

static BOOL cursor_pair(void)
{
    HANDLE handles[2] = {NULL, NULL};
    static TEXT first[2], second[2];
    DWORD bytes, i, cap;
    HRESULT hr;
    BOOL mismatch = FALSE;

    for (i = 0; i < 2; ++i) {
        hr = FilterFindFirst(FilterFullInformation, io.data, sizeof(io.data), &bytes, &handles[i]);
        first_handle(hr, handles[i]);
        if (hr == END_OF_LIST) { skip("no registered filters for cursor comparison"); goto done; }
        if (hr != S_OK) { result_hr("cursor First", hr); goto done; }
        if (!handles[i] || handles[i] == INVALID_HANDLE_VALUE ||
            !sample_full_name(bytes, sizeof(io.data), first[i])) goto done;
    }
    if (lstrcmpiW(first[0], first[1])) { skip("registration list changed between First calls"); goto done; }
    hr = FilterFindNext(handles[0], FilterFullInformation, io.data, sizeof(io.data), &bytes);
    if (hr == END_OF_LIST) { skip("need two registered filters to check short Next position"); goto done; }
    if (hr != S_OK) { result_hr("cursor reference Next", hr); goto done; }
    if (!sample_full_name(bytes, sizeof(io.data), second[0])) goto done;
    hr = FilterFindNext(handles[1], FilterFullInformation, io.data, sizeof(ULONG), &bytes);
    if (hr == END_OF_LIST) { mismatch = TRUE; goto done; }
    if (hr != NEED_SPACE || bytes <= sizeof(ULONG)) { fail("cursor Next did not report required size"); goto done; }
    cap = bytes;
    if (cap > sizeof(io.data)) { skip("cursor record exceeds probe capacity"); goto done; }
    hr = FilterFindNext(handles[1], FilterFullInformation, io.data, cap, &bytes);
    if (hr == NEED_SPACE || hr == END_OF_LIST) { mismatch = TRUE; goto done; }
    if (hr != S_OK) { result_hr("cursor retry Next", hr); goto done; }
    if (!sample_full_name(bytes, cap, second[1])) goto done;
    emit("cursor witness="); quoted(second[0]); emit(" retry="); quoted(second[1]); emit("\r\n");
    mismatch = lstrcmpiW(second[0], second[1]) != 0;
done:
    for (i = 0; i < 2; ++i) {
        if (handles[i] && handles[i] != INVALID_HANDLE_VALUE)
            result_hr("cursor FindClose", FilterFindClose(handles[i]));
    }
    return mismatch;
}

void __cdecl entry(void)
{
    WCHAR dir[MAX_PATH + 1], mode[16];
    BOOL hasDrive = FALSE;
    DWORD len = GetEnvironmentVariableW(L"KUNDOWS_FLT_SCOPE", mode, COUNT_OF(mode));
    if (len && (len >= COUNT_OF(mode) || lstrcmpiW(mode, L"filters"))) {
        fail("KUNDOWS_FLT_SCOPE must be unset or filters"); ExitProcess(1);
    }
    filtersOnly = len != 0;
    msg("FltUserProbe v2 %lu-bit scope=%s\r\n", (DWORD)(8 * sizeof(void *)), filtersOnly ? "filters" : "all");
    len = GetModuleFileNameW(GetModuleHandleW(L"fltlib.dll"), dir, COUNT_OF(dir));
    if (!len || len >= COUNT_OF(dir)) { skip("could not identify loaded DLL"); }
    else { emit("loaded="); quoted(dir); emit("\r\n"); }
    if (!filtersOnly) {
        len = GetWindowsDirectoryW(dir, COUNT_OF(dir));
        hasDrive = len > 2 && len < COUNT_OF(dir) && dir[1] == ':';
        if (hasDrive) { drive[0] = dir[0]; dos_name(drive, TRUE); }
        else skip("no Windows drive root for FilterGetDosName");
    }
    missing_names();
    scan(FiltersStandard, NULL);
    scan(FiltersFull, NULL);
    scan(FiltersBasic, NULL);
    if (chosenFilter[0]) {
        query(FiltersFull); query(FiltersBasic); query(FiltersStandard);
    } else skip("no enumerated minifilter for named query");
    if (filtersOnly) {
        if (chosenFilter[0] && cursor_pair()) {
            if (cursor_pair()) fail("short Next did not preserve the next record on independent searches");
            else skip("cursor witness changed; repeat on a quiet fixture");
        }
        check_handle_count();
    } else {
        scan(VolumesStandard, NULL);
        scan(VolumesBasic, NULL);
        if (chosenFilter[0]) scan(InstancesOfFilter, chosenFilter);
        else skip("no enumerated minifilter for instance scan");
        /* The count may have changed since enumeration: allow newly attached rows. */
        if (reportedEmpty[0] && lstrcmpiW(chosenFilter, reportedEmpty))
            scan(InstancesOfFilter, reportedEmpty);
        if (keyVolume[0] || hasDrive)
            scan(InstancesOfVolume, keyVolume[0] ? keyVolume : drive);
        else skip("no volume name for volume instance scan");
        if (keyInstance[0]) query(InstancesOfFilter);
        else skip("no enumerated named instance for instance query");
    }
    msg("SUMMARY failures=%lu incomplete=%lu\r\n", failures, incomplete);
    ExitProcess(failures ? 1 : incomplete ? 2 : 0);
}
