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

#include "kfd/dispatcher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #e); exit(1); \
} } while (0)

struct client {
    const char *name;
    enum kfd_pre pre;
    enum kfd_post post;
    unsigned get, put, ctx_get, ctx_put, pre_calls, post_calls;
    int edit, stray_context;
    struct kfd_iosb seen, replacement;
    struct kfd_ticket pre_ticket, post_ticket;
};

struct fixture {
    struct kfd_gate *gate;
    struct kfd_operation op;
    struct kfd_packet p;
    struct kfd_registration regs[KFD_MAX_LAYERS];
    struct kfd_binding bindings[KFD_MAX_LAYERS];
    struct client clients[KFD_MAX_LAYERS];
    struct kfd_frame frames[KFD_MAX_LAYERS + 1];
    struct kfd_iosb lower_io, early_io;
    struct kfd_ticket lower_ticket;
    enum kfd_lower lower;
    struct kfd_outcome result;
    unsigned takes, puts, sends, finishes;
    char trace[2048];
};

static void record(struct fixture *f, const char *what, const char *name)
{
    CHECK(strlen(f->trace) + strlen(what) + strlen(name) + 2 <= sizeof(f->trace));
    if (f->trace[0])
        strcat(f->trace, " ");
    strcat(f->trace, what);
    strcat(f->trace, name);
}

static void trace_is(const struct fixture *f, const char *expected)
{
    if (strcmp(f->trace, expected)) {
        fprintf(stderr, "expected [%s], got [%s]\n", expected, f->trace);
        exit(1);
    }
}

static void *new_context(struct client *c)
{
    CHECK(c->ctx_get++ == 0);
    return c;
}

static void consume_context(struct client *c)
{
    CHECK(c->ctx_get == 1 && c->ctx_put++ == 0);
}

static enum kfd_pre pre(void *binding, void *request, const struct kfd_ticket *ticket,
                        struct kfd_iosb *early, void **context)
{
    struct fixture *f = request;
    struct client *c = binding;
    CHECK(c->get == 1 && !c->put && c->pre_calls++ == 0);
    CHECK(*context == NULL);
    record(f, ">", c->name);
    c->pre_ticket = *ticket;
    if (c->pre == KFD_PRE_POST || c->stray_context)
        *context = new_context(c);
    if (c->pre == KFD_PRE_COMPLETE)
        *early = f->early_io;
    return c->pre;
}

static enum kfd_post post(void *binding, void *request, const struct kfd_ticket *ticket,
                          void *context, struct kfd_iosb *io)
{
    struct fixture *f = request;
    struct client *c = binding;
    CHECK(c->get == 1 && !c->put && c->post_calls++ == 0);
    CHECK(context == (c->ctx_get ? c : NULL));
    record(f, "<", c->name);
    c->post_ticket = *ticket;
    c->seen = *io;
    if (c->edit)
        *io = c->replacement;
    if (context && c->post != KFD_POST_PEND)
        consume_context(c);
    return c->post;
}

static enum kfd_lower send(void *request, const struct kfd_ticket *ticket,
                           struct kfd_iosb *completed)
{
    struct fixture *f = request;
    CHECK(f->takes == 1 && !f->puts && f->sends++ == 0);
    record(f, "lower", "");
    f->lower_ticket = *ticket;
    if (f->lower == KFD_LOWER_DONE)
        *completed = f->lower_io;
    return f->lower;
}

static void finish(void *request, const struct kfd_outcome *out)
{
    struct fixture *f = request;
    CHECK(f->op.phase == KFD_RUNNING && !kfd_drained(f->gate));
    CHECK(f->takes == 1 && f->puts == 0 && f->finishes++ == 0);
    CHECK(out->final.status != KFD_STATUS_PENDING);
    record(f, "finish", "");
    f->result = *out;
}

static void put_lease(void *lease)
{
    struct fixture *f = lease;
    size_t i;
    CHECK(f->takes == 1 && f->puts++ == 0);
    for (i = 0; i < f->p.count; ++i) {
        struct client *c = &f->clients[i];
        CHECK(c->get == 1 && c->put++ == 0 && c->ctx_get == c->ctx_put);
    }
    record(f, "put", "");
}

static void setup(struct fixture *f, struct kfd_gate *gate, enum kfd_major major,
                  size_t n)
{
    size_t i;
    CHECK(n <= KFD_MAX_LAYERS);
    memset(f, 0, sizeof(*f));
    f->gate = gate;
    f->p.profile.version = KFD_VERSION;
    f->p.profile.path = KFD_ORDINARY_IRP;
    f->p.profile.major = major;
    f->p.request = f;
    f->p.lease = f;
    f->p.count = n;
    f->p.layers = n ? f->bindings : NULL;
    f->p.lower = send;
    f->p.finish = finish;
    f->p.put = put_lease;
    f->lower = KFD_LOWER_DONE;
    f->lower_io.information = 1;
    f->early_io.status = UINT32_C(0xc0000022);
    for (i = 0; i < n; ++i) {
        f->bindings[i].binding = &f->clients[i];
        f->bindings[i].operation = &f->regs[i];
        f->regs[i].major = major;
        f->regs[i].pre_results = KFD_PRE_POST | KFD_PRE_SKIP | KFD_PRE_COMPLETE;
        f->regs[i].post_results = KFD_POST_DONE;
        f->regs[i].pre = pre;
        f->regs[i].post = post;
        f->clients[i].name = "x";
        f->clients[i].pre = KFD_PRE_POST;
        f->clients[i].post = KFD_POST_DONE;
    }
}

static void take_lease(struct fixture *f)
{
    size_t i;
    CHECK(f->takes++ == 0);
    for (i = 0; i < f->p.count; ++i)
        CHECK(f->clients[i].get++ == 0);
}

static void admit(struct fixture *f)
{
    take_lease(f);
    CHECK(kfd_admit(f->gate, &f->op, &f->p, f->frames, f->p.count) == KFD_OK);
    CHECK(f->op.phase == KFD_READY && f->gate->active && !f->trace[0]);
}

static void retire(struct fixture *f)
{
    size_t i;
    CHECK(f->op.phase == KFD_DELIVERED && f->finishes == 1 && f->puts == 1);
    for (i = 0; i < f->p.count; ++i)
        CHECK(f->clients[i].get == 1 && f->clients[i].put == 1);
    CHECK(kfd_retire(f->gate, &f->op) == KFD_OK);
    CHECK(kfd_retire(f->gate, &f->op) == KFD_E_STATE);
    CHECK(kfd_start(&f->op) == KFD_E_STATE);
}

static void empty(void)
{
    struct fixture f;
    struct kfd_gate g = {0};
    setup(&f, &g, KFD_CREATE, 0);
    take_lease(&f);
    CHECK(kfd_admit(&g, &f.op, &f.p, NULL, 0) == KFD_OK);
    CHECK(kfd_start(&f.op) == KFD_OK);
    trace_is(&f, "lower finish put");
    CHECK(f.result.has_lower && !f.result.protocol_fault);
    CHECK(f.result.final.status == 0 && f.result.final.information == 1);
    retire(&f);
    CHECK(!kfd_drained(&g));
    kfd_stop(&g);
    CHECK(kfd_drained(&g));
}

static void order(void)
{
    struct fixture f;
    struct kfd_gate g = {0};
    unsigned missing;
    for (missing = 0; missing <= 1; ++missing) {
        setup(&f, &g, KFD_CREATE, 4);
        f.clients[0].name = "Silt";
        f.clients[1].name = "Aster";
        f.clients[2].name = "Lichen";
        f.clients[3].name = "Vela";
        f.clients[1].pre = KFD_PRE_SKIP; /* registered post, not subscribed */
        f.regs[2].pre = NULL;            /* post-only gets NULL context */
        f.regs[2].pre_results = 0;
        if (missing) {
            f.lower_io.status = UINT32_C(0xc0000034);
            f.lower_io.information = 0;
        }
        admit(&f);
        CHECK(kfd_start(&f.op) == KFD_OK);
        trace_is(&f, ">Silt >Aster >Vela lower <Vela <Lichen <Silt finish put");
        CHECK(f.clients[0].seen.status == f.lower_io.status);
        CHECK(f.clients[3].seen.information == f.lower_io.information);
        CHECK(f.result.has_lower && f.result.lower.status == f.lower_io.status);
        CHECK(f.result.final.status == f.lower_io.status);
        CHECK(f.result.final.information == f.lower_io.information);
        retire(&f);
    }
    /* A filter may change the working IOSB. Don't normalize a warning or
     * lose pointer-width Information in the separately saved lower result. */
    setup(&f, &g, KFD_READ, 2);
    f.lower_io.status = UINT32_C(0x80000005);
    f.lower_io.information = UINTPTR_MAX - 15;
    f.clients[1].edit = 1;
    f.clients[1].replacement.status = 0;
    f.clients[1].replacement.information = 31;
    admit(&f);
    CHECK(kfd_start(&f.op) == KFD_OK);
    CHECK(f.clients[1].seen.status == f.lower_io.status);
    CHECK(f.clients[1].seen.information == f.lower_io.information);
    CHECK(f.clients[0].seen.status == 0 && f.clients[0].seen.information == 31);
    CHECK(f.result.final.status == 0 && f.result.final.information == 31);
    CHECK(f.result.lower.status == f.lower_io.status);
    CHECK(f.result.lower.information == f.lower_io.information);
    retire(&f);
}

static void early(void)
{
    struct fixture f;
    struct kfd_gate g = {0};
    unsigned allow;
    for (allow = 0; allow <= 1; ++allow) {
        setup(&f, &g, KFD_SET_INFORMATION, 3);
        f.clients[0].name = "Top";
        f.clients[1].name = "Decider";
        f.clients[1].pre = KFD_PRE_COMPLETE;
        if (allow) {
            f.early_io.status = 0;
            f.early_io.information = UINTPTR_MAX - 31;
        }
        admit(&f);
        CHECK(kfd_start(&f.op) == KFD_OK);
        trace_is(&f, ">Top >Decider <Top finish put");
        CHECK(!f.sends && !f.result.has_lower && !f.result.protocol_fault);
        CHECK(f.clients[0].seen.status == f.early_io.status);
        CHECK(f.result.final.information == f.early_io.information);
        retire(&f);
    }
}

static void defer(void)
{
    struct fixture f, late;
    struct kfd_gate g = {0};
    struct kfd_iosb edited = { 0, 9 };
    struct kfd_ticket a, b, lo, post_a, post_b;
    size_t i;
    setup(&f, &g, KFD_READ, 2);
    f.clients[0].name = "Iris";
    f.clients[1].name = "Fern";
    f.lower = KFD_LOWER_PEND;
    f.lower_io.information = UINTPTR_MAX - 17; /* catches x64 narrowing */
    f.p.profile.caps = KFD_DEFER_PRE | KFD_DEFER_LOWER | KFD_DEFER_POST;
    for (i = 0; i < 2; ++i) {
        f.regs[i].pre_results |= KFD_PRE_PEND;
        f.regs[i].post_results |= KFD_POST_PEND;
        f.clients[i].pre = KFD_PRE_PEND;
        f.clients[i].post = KFD_POST_PEND;
    }
    admit(&f);
    CHECK(kfd_start(&f.op) == KFD_OK && f.op.phase == KFD_WAIT_PRE);
    a = f.clients[0].pre_ticket;
    kfd_stop(&g);
    kfd_stop(&g);
    CHECK(!kfd_drained(&g) && f.puts == 0);
    setup(&late, &g, KFD_READ, 1);
    take_lease(&late);
    CHECK(kfd_admit(&g, &late.op, &late.p, late.frames, 1) == KFD_E_CLOSED);
    CHECK(late.op.phase == KFD_NEW && late.puts == 0);
    put_lease(late.p.lease); /* rejected: still wholly caller-owned */
    CHECK(kfd_retire(&g, &f.op) == KFD_E_STATE);
    CHECK(kfd_resume_pre(&f.op, a, KFD_PRE_POST, new_context(&f.clients[0]), NULL)
          == KFD_OK && f.op.phase == KFD_WAIT_PRE);
    b = f.clients[1].pre_ticket;
    CHECK(kfd_resume_pre(&f.op, a, KFD_PRE_SKIP, NULL, NULL) == KFD_E_TICKET);
    CHECK(kfd_resume_pre(&f.op, b, KFD_PRE_POST, new_context(&f.clients[1]), NULL)
          == KFD_OK && f.op.phase == KFD_WAIT_LOWER);
    lo = f.lower_ticket;
    CHECK(kfd_complete_lower(&f.op, lo, NULL) == KFD_E_ARGUMENT);
    CHECK(kfd_complete_lower(&f.op, b, &f.lower_io) == KFD_E_TICKET);
    CHECK(kfd_complete_lower(&f.op, lo, &f.lower_io) == KFD_OK);
    CHECK(f.op.phase == KFD_WAIT_POST && !f.puts);
    CHECK(f.clients[1].seen.information == f.lower_io.information);
    post_b = f.clients[1].post_ticket;
    CHECK(kfd_complete_lower(&f.op, lo, &f.lower_io) == KFD_E_STATE);
    consume_context(&f.clients[1]);
    CHECK(kfd_resume_post(&f.op, post_b, &edited) == KFD_OK);
    CHECK(f.op.phase == KFD_WAIT_POST && !kfd_drained(&g));
    CHECK(f.clients[0].seen.information == edited.information);
    post_a = f.clients[0].post_ticket;
    CHECK(kfd_resume_post(&f.op, post_b, &f.lower_io) == KFD_E_TICKET);
    consume_context(&f.clients[0]);
    CHECK(kfd_resume_post(&f.op, post_a, &edited) == KFD_OK);
    CHECK(kfd_resume_post(&f.op, post_a, &edited) == KFD_E_STATE);
    trace_is(&f, ">Iris >Fern lower <Fern <Iris finish put");
    CHECK(f.result.lower.information == f.lower_io.information);
    CHECK(f.result.final.information == edited.information && !kfd_drained(&g));
    retire(&f);
    CHECK(kfd_drained(&g));
}

static void owners(void)
{
    struct fixture f, other;
    struct kfd_gate g = {0}, foreign = {0};
    struct kfd_ticket old, current;
    struct kfd_iosb cancelled = { UINT32_C(0xc0000120), 0 };
    setup(&f, &g, KFD_WRITE, 2);
    f.clients[1].pre = KFD_PRE_PEND;
    f.regs[1].pre_results |= KFD_PRE_PEND;
    f.p.profile.caps = KFD_DEFER_PRE;
    admit(&f);
    CHECK(kfd_start(&f.op) == KFD_OK);
    old = f.clients[1].pre_ticket;
    setup(&other, &g, KFD_WRITE, 0);
    admit(&other);
    CHECK(kfd_start(&other.op) == KFD_OK);
    CHECK(kfd_retire(&foreign, &other.op) == KFD_E_STATE);
    retire(&other);
    CHECK(g.active == 1);
    /* Cancel won in the pre owner's queue; only that owner hands back. */
    CHECK(kfd_resume_pre(&f.op, old, KFD_PRE_COMPLETE, NULL, &cancelled) == KFD_OK);
    CHECK(kfd_resume_pre(&f.op, old, KFD_PRE_SKIP, NULL, NULL) == KFD_E_STATE);
    trace_is(&f, ">x >x <x finish put");
    CHECK(!f.sends && !f.result.has_lower && f.result.final.status == cancelled.status);
    retire(&f);
    /* Reuse the exact storage in the same still-live gate. */
    setup(&f, &g, KFD_WRITE, 2);
    f.clients[1].pre = KFD_PRE_PEND;
    f.regs[1].pre_results |= KFD_PRE_PEND;
    f.p.profile.caps = KFD_DEFER_PRE;
    admit(&f);
    CHECK(kfd_start(&f.op) == KFD_OK && f.op.phase == KFD_WAIT_PRE);
    current = f.clients[1].pre_ticket;
    CHECK(old.turn == current.turn && old.request_id != current.request_id);
    CHECK(kfd_resume_pre(&f.op, old, KFD_PRE_COMPLETE, NULL, &cancelled)
          == KFD_E_TICKET);
    old = current;
    old.gate = &foreign;
    CHECK(kfd_resume_pre(&f.op, old, KFD_PRE_COMPLETE, NULL, &cancelled)
          == KFD_E_TICKET);
    CHECK(kfd_resume_pre(&f.op, current, KFD_PRE_SKIP, NULL, NULL) == KFD_OK);
    CHECK(f.result.has_lower && f.result.final.status == 0);
    retire(&f);
}

static void negotiate(void)
{
    struct fixture f;
    struct kfd_gate g = {0};
    struct kfd_profile p;
    struct kfd_registration r;
    setup(&f, &g, KFD_WRITE, 2);
    p = f.p.profile;
    r = f.regs[0];
    CHECK(kfd_negotiate(&p, &r) == KFD_OK);
    ++p.version;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    p = f.p.profile;
    p.path = KFD_OTHER_PATH;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    p = f.p.profile;
    p.major = (enum kfd_major)55;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    p = f.p.profile;
    p.caps = 128;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    p = f.p.profile;
    r.flags = 1;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    r = f.regs[0];
    r.pre_results |= KFD_PRE_OTHER;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    r = f.regs[0];
    r.pre_results |= KFD_PRE_PEND;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    r = f.regs[0];
    r.post_results |= KFD_POST_PEND;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    r = f.regs[0];
    r.pre = NULL;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_ARGUMENT);
    r.pre_results = 0;
    CHECK(kfd_negotiate(&p, &r) == KFD_OK); /* post-only */
    r.post = NULL;
    r.post_results = 0;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_ARGUMENT);
    r.pre = pre;
    r.pre_results = KFD_PRE_POST;
    CHECK(kfd_negotiate(&p, &r) == KFD_E_UNSUPPORTED);
    r.pre_results = KFD_PRE_SKIP;
    CHECK(kfd_negotiate(&p, &r) == KFD_OK); /* pre-only */
    /* A bad last descriptor cannot get silently dropped after the first pre. */
    take_lease(&f);
    f.regs[1].major = KFD_CREATE;
    CHECK(kfd_admit(&g, &f.op, &f.p, f.frames, 2) == KFD_E_UNSUPPORTED);
    f.regs[1].major = p.major;
    f.bindings[1].binding = NULL;
    CHECK(kfd_admit(&g, &f.op, &f.p, f.frames, 2) == KFD_E_ARGUMENT);
    f.bindings[1].binding = &f.clients[1];
    f.p.put = NULL;
    CHECK(kfd_admit(&g, &f.op, &f.p, f.frames, 2) == KFD_E_ARGUMENT);
    CHECK(!g.issued && !g.active && f.op.phase == KFD_NEW && !f.trace[0]);
    put_lease(&f);
}

static void bound(void)
{
    struct fixture f;
    struct kfd_gate g = {0};
    size_t i;
    setup(&f, &g, KFD_READ, KFD_MAX_LAYERS);
    take_lease(&f);
    f.frames[KFD_MAX_LAYERS].context = &g;
    ++f.p.count;
    CHECK(kfd_admit(&g, &f.op, &f.p, f.frames, SIZE_MAX) == KFD_E_LIMIT);
    --f.p.count;
    CHECK(kfd_admit(&g, &f.op, &f.p, f.frames, f.p.count - 1) == KFD_E_LIMIT);
    CHECK(kfd_admit(&g, &f.op, &f.p, NULL, f.p.count) == KFD_E_LIMIT);
    CHECK(!f.trace[0] && !g.active && !g.issued);
    CHECK(kfd_admit(&g, &f.op, &f.p, f.frames, f.p.count) == KFD_OK);
    CHECK(kfd_admit(&g, &f.op, &f.p, f.frames, f.p.count) == KFD_E_STATE);
    CHECK(kfd_start(&f.op) == KFD_OK);
    CHECK(f.frames[KFD_MAX_LAYERS].context == &g);
    for (i = 0; i < f.p.count; ++i)
        CHECK(f.clients[i].pre_calls == 1 && f.clients[i].post_calls == 1);
    retire(&f);
    setup(&f, &g, KFD_READ, 1);
    f.regs[0].pre_results = KFD_PRE_SKIP;
    f.regs[0].post = NULL;
    f.regs[0].post_results = 0;
    f.clients[0].pre = KFD_PRE_SKIP;
    take_lease(&f);
    g.issued = UINT64_MAX - 1; /* exercise the last issuable identity */
    CHECK(kfd_admit(&g, &f.op, &f.p, NULL, 0) == KFD_OK);
    CHECK(kfd_start(&f.op) == KFD_OK);
    trace_is(&f, ">x lower finish put");
    retire(&f);
    setup(&f, &g, KFD_READ, 0);
    take_lease(&f);
    CHECK(kfd_admit(&g, &f.op, &f.p, NULL, 0) == KFD_E_LIMIT);
    CHECK(f.op.phase == KFD_NEW && !g.active);
    put_lease(&f);
}

static void fault(void)
{
    struct fixture f;
    struct kfd_gate g = {0};
    struct kfd_ticket t;
    struct kfd_iosb actual = { UINT32_C(0xc0000034), 0 };
    unsigned variant;
    for (variant = 0; variant < 4; ++variant) {
        setup(&f, &g, KFD_CREATE, 2);
        f.clients[0].edit = 1; /* a fault is sticky even across post edits */
        if (variant == 0)
            f.clients[1].pre = (enum kfd_pre)99;
        else if (variant == 1) {
            f.regs[1].pre_results = KFD_PRE_POST;
            f.clients[1].pre = KFD_PRE_SKIP; /* known, but not declared */
        } else if (variant == 2) {
            f.clients[1].pre = KFD_PRE_COMPLETE;
            f.early_io.status = KFD_STATUS_PENDING;
        } else {
            f.clients[1].pre = KFD_PRE_SKIP;
            f.clients[1].stray_context = 1;
        }
        admit(&f);
        CHECK(kfd_start(&f.op) == KFD_E_PROTOCOL);
        CHECK(f.op.phase == KFD_FAULTED && f.op.fault_site == KFD_SITE_PRE);
        trace_is(&f, ">x >x");
        t = f.op.ticket;
        CHECK(kfd_recover_fault(&f.op, t, &actual) == KFD_E_ARGUMENT);
        CHECK(!f.sends && !f.finishes && !f.puts && g.active == 1);
        if (variant == 3) {
            CHECK(f.op.unclaimed_context == &f.clients[1]);
            consume_context(&f.clients[1]); /* recovered by offending owner */
        }
        CHECK(kfd_recover_fault(&f.op, t, NULL) == KFD_OK);
        CHECK(kfd_recover_fault(&f.op, t, NULL) == KFD_E_STATE);
        trace_is(&f, ">x >x <x finish put");
        CHECK(f.result.protocol_fault && !f.result.has_lower);
        CHECK(f.result.final.status == KFD_STATUS_PROTOCOL_ERROR);
        retire(&f);
    }
    setup(&f, &g, KFD_READ, 2);
    f.clients[1].post = (enum kfd_post)99;
    admit(&f);
    CHECK(kfd_start(&f.op) == KFD_E_PROTOCOL && f.op.fault_site == KFD_SITE_POST);
    CHECK(f.op.phase == KFD_FAULTED && f.finishes == 0 && f.puts == 0);
    CHECK(kfd_recover_fault(&f.op, f.clients[1].post_ticket, NULL) == KFD_OK);
    trace_is(&f, ">x >x lower <x <x finish put");
    CHECK(f.result.has_lower && f.result.lower.status == 0);
    CHECK(f.result.final.status == KFD_STATUS_PROTOCOL_ERROR);
    retire(&f);
    setup(&f, &g, KFD_WRITE, 1);
    f.lower = KFD_LOWER_PEND; /* undeclared: native lower can still be live */
    admit(&f);
    CHECK(kfd_start(&f.op) == KFD_E_PROTOCOL && f.op.fault_site == KFD_SITE_LOWER);
    kfd_stop(&g);
    CHECK(!kfd_drained(&g) && !f.puts);
    trace_is(&f, ">x lower");
    CHECK(kfd_complete_lower(&f.op, f.lower_ticket, &actual) == KFD_E_STATE);
    /* The lower owner has now surrendered ownership and supplied its IOSB. */
    CHECK(kfd_recover_fault(&f.op, f.lower_ticket, &actual) == KFD_OK);
    CHECK(f.result.has_lower && f.result.lower.status == actual.status);
    CHECK(f.result.protocol_fault && f.result.final.information == 0);
    CHECK(f.result.final.status == KFD_STATUS_PROTOCOL_ERROR);
    retire(&f);
    CHECK(kfd_drained(&g));
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"empty", empty}, {"order", order}, {"early", early}, {"defer", defer},
        {"owners", owners}, {"negotiate", negotiate}, {"bound", bound}, {"fault", fault}
    };
    size_t i;
    if (argc == 2)
        for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
            if (!strcmp(argv[1], cases[i].name)) {
                cases[i].run();
                printf("%s: pass (%u-bit host)\n", cases[i].name,
                       (unsigned)(sizeof(void *) * 8));
                return 0;
            }
    return 2;
}
