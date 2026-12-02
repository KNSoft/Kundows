/* SPDX-License-Identifier: MIT. Process-local services and independent SDK
 * observer. AccessCheck uses real impersonation tokens; no impersonation
 * of another user, ACL changes to system objects, or device opens. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void Fail(const char *what, int line)
{
    fprintf(stderr, "FAIL %s:%d (%s)\n", what, line, sizeof(void *) == 4 ? "x86" : "x64");
    exit(1);
}
#define CHECK(e) do { if (!(e)) Fail(#e, __LINE__); } while (0)

#ifdef TEST_LOCKS
static SRWLOCK Mutex = SRWLOCK_INIT;
static CONDITION_VARIABLE Cv = CONDITION_VARIABLE_INIT;
void Set(volatile LONG *p)
{
    AcquireSRWLockExclusive(&Mutex);
    InterlockedExchange(p, 1);
    WakeAllConditionVariable(&Cv);
    ReleaseSRWLockExclusive(&Mutex);
}
void Wait(volatile LONG *p)
{
    AcquireSRWLockExclusive(&Mutex);
    while (!*p) CHECK(SleepConditionVariableSRW(&Cv, &Mutex, 10000, 0));
    ReleaseSRWLockExclusive(&Mutex);
}
typedef void (WINAPI *WORKER)(void *);
typedef struct { WORKER Fn; void *Arg; } JOB;
static DWORD WINAPI Run(void *ctx)
{
    JOB job = *(JOB *)ctx;
    free(ctx);
    job.Fn(job.Arg);
    return 0;
}
void *Start(WORKER fn, void *arg)
{
    JOB *job = malloc(sizeof(*job));
    HANDLE h;
    CHECK(job);
    job->Fn = fn;
    job->Arg = arg;
    h = CreateThread(NULL, 0, Run, job, 0, NULL);
    CHECK(h);
    return h;
}
void Join(void *h)
{
    CHECK(WaitForSingleObject(h, 10000) == WAIT_OBJECT_0);
    CHECK(CloseHandle(h));
}

/* The test's fresh private directory, one ordinary delete-on-close file. */
static const WCHAR ScratchName[] = L"FltLockClient.tmp";
static const char Contents[] = "client lock: retained file\n";
void *ScratchCreate(void)
{
    DWORD written;
    HANDLE h = CreateFileW(ScratchName, GENERIC_READ | GENERIC_WRITE | DELETE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(h, Contents, sizeof(Contents)-1, &written, NULL) && written == sizeof(Contents)-1);
    return h;
}
void *ScratchRetain(void *h)
{
    HANDLE saved;
    CHECK(DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &saved,
                          0, FALSE, DUPLICATE_SAME_ACCESS));
    return saved;
}
void ScratchRead(void *h)
{
    LARGE_INTEGER start = {0};
    char bytes[sizeof(Contents)];
    DWORD count;
    CHECK(SetFilePointerEx(h, start, NULL, FILE_BEGIN));
    CHECK(ReadFile(h, bytes, sizeof(bytes), &count, NULL));
    CHECK(count == sizeof(Contents)-1 && !memcmp(bytes, Contents, count));
}
void ScratchClose(void *h) { CHECK(CloseHandle(h)); }
void ScratchGone(void)
{
    CHECK(GetFileAttributesW(ScratchName) == INVALID_FILE_ATTRIBUTES &&
          GetLastError() == ERROR_FILE_NOT_FOUND);
}
#endif

#ifdef TEST_SD
static DWORD System[SECURITY_MAX_SID_SIZE / sizeof(DWORD)];
static DWORD Admins[SECURITY_MAX_SID_SIZE / sizeof(DWORD)];
static DWORD Users[SECURITY_MAX_SID_SIZE / sizeof(DWORD)];
void GetSids(PSID *system, PSID *admins)
{
    DWORD n = sizeof(System);
    CHECK(CreateWellKnownSid(WinLocalSystemSid, NULL, System, &n));
    n = sizeof(Admins);
    CHECK(CreateWellKnownSid(WinBuiltinAdministratorsSid, NULL, Admins, &n));
    n = sizeof(Users);
    CHECK(CreateWellKnownSid(WinBuiltinUsersSid, NULL, Users, &n));
    *system = System;
    *admins = Admins;
}
static BOOL Granted(PSECURITY_DESCRIPTOR sd, HANDLE token, DWORD access)
{
    GENERIC_MAPPING map = {1, 1, 1, STANDARD_RIGHTS_ALL | 1};
    PRIVILEGE_SET priv;
    DWORD len = sizeof(priv), granted;
    BOOL allowed;
    CHECK(AccessCheck(sd, token, access, &map, &priv, &len, &granted, &allowed));
    if (allowed) CHECK((granted & access) == access);
    return allowed;
}
void CheckAccess(PSECURITY_DESCRIPTOR descriptor, DWORD mask)
{
    SECURITY_DESCRIPTOR sd;
    PACL acl;
    BOOL present, defaulted, admin, system;
    DWORD i, seenSystem = 0, seenAdmins = 0;
    HANDLE process, caller, limited, restricted;
    SID_AND_ATTRIBUTES limit = { Users, 0 };
    CHECK(IsValidSecurityDescriptor(descriptor));
    CHECK(GetSecurityDescriptorDacl(descriptor, &present, &acl, &defaulted));
    CHECK(present && acl && IsValidAcl(acl));
    for (i = 0; i < acl->AceCount; ++i)
    {
        ACCESS_ALLOWED_ACE *ace;
        CHECK(GetAce(acl, i, (void **)&ace));
        CHECK(ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE && ace->Mask == mask);
        if (EqualSid(&ace->SidStart, System)) ++seenSystem;
        else if (EqualSid(&ace->SidStart, Admins)) ++seenAdmins;
        else Fail("unexpected trustee", __LINE__);
    }
    CHECK(seenAdmins == 1 && seenSystem == 1);

    /* Object creation would assign an owner and group. AccessCheck needs
     * both; use a separate descriptor with the candidate's unmodified DACL. */
    CHECK(InitializeSecurityDescriptor(&sd, SECURITY_DESCRIPTOR_REVISION));
    CHECK(SetSecurityDescriptorOwner(&sd, System, FALSE));
    CHECK(SetSecurityDescriptorGroup(&sd, Admins, FALSE));
    CHECK(SetSecurityDescriptorDacl(&sd, TRUE, acl, FALSE));
    CHECK(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &process));
    CHECK(DuplicateToken(process, SecurityImpersonation, &caller));
    CHECK(CheckTokenMembership(caller, Admins, &admin));
    CHECK(CheckTokenMembership(caller, System, &system));
    CHECK(Granted(&sd, caller, 1) == (admin || system));
    CHECK(Granted(&sd, caller, DELETE) == ((admin || system) && (mask & DELETE)));
    CHECK(CreateRestrictedToken(process, DISABLE_MAX_PRIVILEGE, 0, NULL, 0, NULL,
                                1, &limit, &limited));
    CHECK(DuplicateToken(limited, SecurityImpersonation, &restricted));
    CHECK(!Granted(&sd, restricted, 1));
    CHECK(CloseHandle(restricted) && CloseHandle(limited) && CloseHandle(caller) && CloseHandle(process));
    printf("PASS DACL mask=%08lx caller.connect=%d restricted.connect=0\n", mask, admin || system);
}
#endif
