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
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

void fail(const char *expr, int line)
{
    fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    fflush(stderr);
    ExitProcess(1);
}
#define CHECK(x) do { if (!(x)) fail(#x, __LINE__); } while (0)

static __declspec(thread) struct { void *p; int shared; } held[8];
static __declspec(thread) int depth;
int hostDepth(void) { return depth; }
void hostLock(void *p, int shared)
{
    int i;
    CHECK(depth < 8);
    for (i = 0; i < depth; ++i) CHECK(held[i].p != p);
    if (shared) AcquireSRWLockShared(p); else AcquireSRWLockExclusive(p);
    held[depth].p = p;
    held[depth++].shared = shared;
}
void hostUnlock(void *p)
{
    CHECK(depth && held[depth-1].p == p);
    if (held[--depth].shared) ReleaseSRWLockShared(p); else ReleaseSRWLockExclusive(p);
}
static CONDITION_VARIABLE cv = CONDITION_VARIABLE_INIT;
static SRWLOCK events = SRWLOCK_INIT;
void hostSet(volatile long *p)
{
    AcquireSRWLockExclusive(&events);
    *p = 1;
    WakeAllConditionVariable(&cv);
    ReleaseSRWLockExclusive(&events);
}
void hostWait(volatile long *p)
{
    CHECK(!depth);
    AcquireSRWLockExclusive(&events);
    while (!*p) CHECK(SleepConditionVariableSRW(&cv, &events, 30000, 0));
    ReleaseSRWLockExclusive(&events);
}
typedef void (__stdcall *Worker)(void *);
typedef struct { Worker fn; void *context; } JOB;
static DWORD WINAPI run(void *v)
{
    JOB j = *(JOB *)v;
    free(v);
    j.fn(j.context);
    CHECK(!depth);
    return 0;
}
void *hostThread(Worker fn, void *v)
{
    JOB *j = malloc(sizeof(*j));
    HANDLE h;
    CHECK(j);
    j->fn = fn; j->context = v;
    h = CreateThread(NULL, 0, run, j, 0, NULL);
    CHECK(h != NULL);
    return h;
}
void hostJoin(void *h) { CHECK(WaitForSingleObject(h, 10000) == WAIT_OBJECT_0); CloseHandle(h); }
void hostJoinOnly(void *h) { CHECK(WaitForSingleObject(h, 30000) == WAIT_OBJECT_0); }
void hostClose(void *h) { CHECK(CloseHandle(h)); }
void hostExit(void) { ExitThread(0); }
unsigned long long hostTicks(void) { return GetTickCount64(); }
void hostSlowRead(void) { Sleep(10500); } /* Positive, user-process-only read latency. */

/* OS boundaries for one private queue and the ordinary loader lane. No
 * executable work is accepted by a simulated shared executive pool. */
static SRWLOCK fifoLock = SRWLOCK_INIT, loader = SRWLOCK_INIT;
static CONDITION_VARIABLE fifoCv = CONDITION_VARIABLE_INIT;
static LIST_ENTRY fifo;
static __declspec(thread) int loaderOwner;
static LONG loaderInUse;
void hostEnterLoad(void)
{
    AcquireSRWLockExclusive(&loader); CHECK(!loaderOwner); loaderOwner=1;
    CHECK(InterlockedExchange(&loaderInUse,1)==0);
}
void hostLeaveLoad(void)
{
    CHECK(loaderOwner && InterlockedExchange(&loaderInUse,0)==1);
    loaderOwner=0; ReleaseSRWLockExclusive(&loader);
}
int hostOwnsLoad(void) { return loaderOwner; }
int hostLoadInUse(void) { return InterlockedCompareExchange(&loaderInUse,0,0); }
void hostInitQueue(void) { fifo.Flink=fifo.Blink=&fifo; }
void hostInsert(LIST_ENTRY *entry)
{
    AcquireSRWLockExclusive(&fifoLock);
    entry->Flink=&fifo; entry->Blink=fifo.Blink; fifo.Blink->Flink=entry; fifo.Blink=entry;
    WakeConditionVariable(&fifoCv); ReleaseSRWLockExclusive(&fifoLock);
}
LIST_ENTRY *hostRemove(void)
{
    LIST_ENTRY *entry;
    AcquireSRWLockExclusive(&fifoLock);
    while (fifo.Flink==&fifo) CHECK(SleepConditionVariableSRW(&fifoCv,&fifoLock,30000,0));
    entry=fifo.Flink; fifo.Flink=entry->Flink; fifo.Flink->Blink=&fifo;
    ReleaseSRWLockExclusive(&fifoLock); return entry;
}
