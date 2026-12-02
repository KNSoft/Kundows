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

/* Host test of the serialized adapter protocol: the completion event is
 * published before the send hook returns. No sleeps or lucky race ordering. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "kfd/dispatcher.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #e); exit(1); \
} } while (0)

struct handoff {
    CRITICAL_SECTION gate_lock;
    struct kfd_gate gate;
    struct kfd_operation op;
    HANDLE sent, queued, start_returned, in_put, allow_put;
    struct kfd_ticket offered;
    DWORD origin;
    unsigned finished, released;
};

static void wait_for(HANDLE event)
{
    CHECK(WaitForSingleObject(event, 5000) == WAIT_OBJECT_0);
}

static enum kfd_lower offer(void *ctx, const struct kfd_ticket *t, struct kfd_iosb *io)
{
    struct handoff *h = ctx;
    (void)io;
    CHECK(GetCurrentThreadId() == h->origin);
    h->offered = *t;
    CHECK(SetEvent(h->sent));
    wait_for(h->queued);
    return KFD_LOWER_PEND;
}

static void finish(void *ctx, const struct kfd_outcome *out)
{
    struct handoff *h = ctx;
    CHECK(GetCurrentThreadId() != h->origin);
    CHECK(out->has_lower && out->lower.status == UINT32_C(0xc0000120));
    CHECK(out->final.status == out->lower.status && !out->final.information);
    CHECK(h->finished++ == 0);
}

static void release(void *ctx)
{
    struct handoff *h = ctx;
    CHECK(h->finished == 1 && h->released++ == 0);
    CHECK(SetEvent(h->in_put));
    wait_for(h->allow_put);
}

static DWORD WINAPI completion_owner(void *ctx)
{
    struct handoff *h = ctx;
    struct kfd_ticket queued;
    struct kfd_iosb actual = { UINT32_C(0xc0000120), 0 };
    wait_for(h->sent);
    queued = h->offered; /* event data has its own lifetime; don't touch op */
    EnterCriticalSection(&h->gate_lock);
    kfd_stop(&h->gate);
    CHECK(!kfd_drained(&h->gate));
    LeaveCriticalSection(&h->gate_lock);
    CHECK(SetEvent(h->queued));
    wait_for(h->start_returned); /* acquire exclusive pump ownership */
    CHECK(kfd_complete_lower(&h->op, queued, &actual) == KFD_OK);
    CHECK(kfd_complete_lower(&h->op, queued, &actual) == KFD_E_STATE);
    EnterCriticalSection(&h->gate_lock);
    CHECK(!kfd_drained(&h->gate));
    CHECK(kfd_retire(&h->gate, &h->op) == KFD_OK);
    CHECK(kfd_drained(&h->gate));
    LeaveCriticalSection(&h->gate_lock);
    return 0;
}

int main(void)
{
    struct handoff h = {0};
    struct kfd_packet p = {0};
    HANDLE worker;
    InitializeCriticalSection(&h.gate_lock);
    h.sent = CreateEventW(NULL, TRUE, FALSE, NULL);
    h.queued = CreateEventW(NULL, TRUE, FALSE, NULL);
    h.start_returned = CreateEventW(NULL, TRUE, FALSE, NULL);
    h.in_put = CreateEventW(NULL, TRUE, FALSE, NULL);
    h.allow_put = CreateEventW(NULL, TRUE, FALSE, NULL);
    CHECK(h.sent && h.queued && h.start_returned && h.in_put && h.allow_put);
    h.origin = GetCurrentThreadId();
    p.profile.version = KFD_VERSION;
    p.profile.major = KFD_READ;
    p.profile.path = KFD_ORDINARY_IRP;
    p.profile.caps = KFD_DEFER_LOWER;
    p.request = p.lease = &h;
    p.lower = offer;
    p.finish = finish;
    p.put = release;
    EnterCriticalSection(&h.gate_lock);
    CHECK(kfd_admit(&h.gate, &h.op, &p, NULL, 0) == KFD_OK);
    LeaveCriticalSection(&h.gate_lock);
    worker = CreateThread(NULL, 0, completion_owner, &h, 0, NULL);
    CHECK(worker);
    CHECK(kfd_start(&h.op) == KFD_OK && h.op.phase == KFD_WAIT_LOWER);
    CHECK(SetEvent(h.start_returned));
    wait_for(h.in_put); /* last release hook in flight on the other thread */
    EnterCriticalSection(&h.gate_lock);
    CHECK(!kfd_drained(&h.gate));
    LeaveCriticalSection(&h.gate_lock);
    CHECK(SetEvent(h.allow_put));
    wait_for(worker);
    CHECK(h.op.phase == KFD_RETIRED && h.finished == 1 && h.released == 1);
    CHECK(CloseHandle(worker) && CloseHandle(h.allow_put) && CloseHandle(h.in_put) &&
          CloseHandle(h.start_returned) && CloseHandle(h.queued) && CloseHandle(h.sent));
    DeleteCriticalSection(&h.gate_lock);
    puts("early event, cross-thread handoff and drain barrier: pass");
    return 0;
}
