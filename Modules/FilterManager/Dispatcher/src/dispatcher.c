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

#if defined(KFD_REQUIRE_FREESTANDING) && (!defined(__STDC_HOSTED__) || __STDC_HOSTED__ != 0)
#error KFD_REQUIRE_FREESTANDING requires __STDC_HOSTED__ == 0
#endif

static enum kfd_rc check_profile(const struct kfd_profile *p)
{
    const unsigned caps = KFD_DEFER_PRE | KFD_DEFER_LOWER | KFD_DEFER_POST;
    if (!p)
        return KFD_E_ARGUMENT;
    if (p->version != KFD_VERSION || p->path != KFD_ORDINARY_IRP ||
        (p->caps & ~caps) != 0)
        return KFD_E_UNSUPPORTED;
    switch (p->major) {
    case KFD_CREATE:
    case KFD_READ:
    case KFD_WRITE:
    case KFD_SET_INFORMATION:
        return KFD_OK;
    default:
        return KFD_E_UNSUPPORTED;
    }
}

static enum kfd_rc check_registration(const struct kfd_profile *p,
                                      const struct kfd_registration *r)
{
    const unsigned immediate = KFD_PRE_SKIP | KFD_PRE_POST | KFD_PRE_COMPLETE;
    const unsigned pre = immediate | KFD_PRE_PEND;
    const unsigned post = KFD_POST_DONE | KFD_POST_PEND;
    if (!r)
        return KFD_E_ARGUMENT;
    if (r->major != p->major || r->flags != 0 ||
        (r->pre_results & ~pre) || (r->post_results & ~post))
        return KFD_E_UNSUPPORTED;
    if ((!r->pre && !r->post) ||
        ((!r->pre) != (!r->pre_results)) || ((!r->post) != (!r->post_results)))
        return KFD_E_ARGUMENT;
    if ((r->pre && !(r->pre_results & immediate)) ||
        ((r->pre_results & KFD_PRE_POST) && !r->post) ||
        ((r->pre_results & KFD_PRE_PEND) && !(p->caps & KFD_DEFER_PRE)) ||
        ((r->post_results & KFD_POST_PEND) && !(p->caps & KFD_DEFER_POST)))
        return KFD_E_UNSUPPORTED;
    return KFD_OK;
}

enum kfd_rc kfd_negotiate(const struct kfd_profile *profile,
                          const struct kfd_registration *registration)
{
    enum kfd_rc rc = check_profile(profile);
    return rc == KFD_OK ? check_registration(profile, registration) : rc;
}

enum kfd_rc kfd_admit(struct kfd_gate *gate, struct kfd_operation *op,
                      const struct kfd_packet *p,
                      struct kfd_frame *frames, size_t capacity)
{
    size_t i, posts = 0;
    enum kfd_rc rc;
    if (!gate || !op || !p)
        return KFD_E_ARGUMENT;
    if (op->phase != KFD_NEW)
        return KFD_E_STATE;
    if (gate->closed)
        return KFD_E_CLOSED;
    if (gate->issued == UINT64_MAX || gate->active == SIZE_MAX ||
        p->count > KFD_MAX_LAYERS)
        return KFD_E_LIMIT;
    if (!p->lower || !p->finish || !p->put || !p->request || !p->lease ||
        (p->count && !p->layers))
        return KFD_E_ARGUMENT;
    rc = check_profile(&p->profile); /* including an empty snapshot */
    if (rc != KFD_OK)
        return rc;
    for (i = 0; i < p->count; ++i) {
        const struct kfd_binding *b = &p->layers[i];
        if (!b->binding)
            return KFD_E_ARGUMENT;
        rc = check_registration(&p->profile, b->operation);
        if (rc != KFD_OK)
            return rc;
        if (b->operation->post)
            ++posts;
    }
    if (posts > capacity || (posts && !frames))
        return KFD_E_LIMIT;

    /* Commit last. No failing path has taken any part of the lease. */
    op->ticket.gate = gate;
    op->ticket.request_id = ++gate->issued;
    ++gate->active;
    op->packet = p;
    op->frames = frames;
    op->outcome.final.status = KFD_STATUS_PENDING;
    op->phase = KFD_READY;
    return KFD_OK;
}

void kfd_stop(struct kfd_gate *gate)
{
    gate->closed = 1;
}

int kfd_drained(const struct kfd_gate *gate)
{
    return gate->closed && !gate->active;
}

enum kfd_rc kfd_retire(struct kfd_gate *gate, struct kfd_operation *op)
{
    if (!gate || !op)
        return KFD_E_ARGUMENT;
    if (op->phase != KFD_DELIVERED || gate != op->ticket.gate || !gate->active)
        return KFD_E_STATE;
    op->phase = KFD_RETIRED;
    --gate->active;
    return KFD_OK;
}

static enum kfd_rc claim(const struct kfd_operation *op, enum kfd_phase phase,
                         struct kfd_ticket t)
{
    if (!op)
        return KFD_E_ARGUMENT;
    if (op->phase != phase)
        return KFD_E_STATE;
    if (t.gate != op->ticket.gate || t.request_id != op->ticket.request_id ||
        t.turn != op->ticket.turn)
        return KFD_E_TICKET;
    return KFD_OK;
}

static void deny(struct kfd_operation *op)
{
    op->outcome.final.status = KFD_STATUS_PROTOCOL_ERROR;
    op->outcome.final.information = 0;
}

static enum kfd_rc fault(struct kfd_operation *op, enum kfd_site site, void *unclaimed)
{
    op->fault_site = site;
    op->unclaimed_context = unclaimed;
    op->outcome.protocol_fault = 1;
    deny(op);
    op->phase = KFD_FAULTED;
    return KFD_E_PROTOCOL;
}

static void subscribe(struct kfd_operation *op, void *context)
{
    /* The pre cursor never backs up. At most one frame per admitted post. */
    op->frames[op->depth].layer = op->layer;
    op->frames[op->depth].context = context;
    ++op->depth;
}

static enum kfd_rc unwind(struct kfd_operation *op)
{
    const struct kfd_packet *p = op->packet;
    while (op->depth) {
        const struct kfd_frame *f = &op->frames[--op->depth];
        const struct kfd_binding *b = &p->layers[f->layer];
        enum kfd_post decision;
        op->layer = f->layer;
        ++op->ticket.turn;
        /* On a protocol violation still return earlier promised contexts;
         * no post may turn the latched fault into success. */
        if (op->outcome.protocol_fault)
            deny(op);
        decision = b->operation->post(b->binding, p->request, &op->ticket,
                                       f->context, &op->outcome.final);
        if (!(b->operation->post_results & (unsigned)decision) ||
            op->outcome.final.status == KFD_STATUS_PENDING)
            return fault(op, KFD_SITE_POST, NULL);
        switch (decision) {
        case KFD_POST_DONE:
            break;
        case KFD_POST_PEND:
            op->phase = KFD_WAIT_POST;
            return KFD_OK;
        default:
            return fault(op, KFD_SITE_POST, NULL);
        }
    }
    if (op->outcome.protocol_fault)
        deny(op);
    {
        kfd_put_fn put = p->put;
        void *lease = p->lease;
        op->packet = NULL;
        op->frames = NULL;
        p->finish(p->request, &op->outcome);
        put(lease); /* no more reads of the packet, request or snapshot */
    }
    op->phase = KFD_DELIVERED;
    return KFD_OK;
}

static enum kfd_rc settled_lower(struct kfd_operation *op,
                                 const struct kfd_iosb *io)
{
    if (io->status == KFD_STATUS_PENDING)
        return fault(op, KFD_SITE_LOWER, NULL);
    op->outcome.lower = *io;
    op->outcome.has_lower = 1;
    op->outcome.final = *io;
    return unwind(op);
}

static enum kfd_rc send_lower(struct kfd_operation *op)
{
    const struct kfd_packet *p = op->packet;
    struct kfd_iosb io = { KFD_STATUS_PENDING, 0 };
    ++op->ticket.turn;
    switch (p->lower(p->request, &op->ticket, &io)) {
    case KFD_LOWER_DONE:
        return settled_lower(op, &io);
    case KFD_LOWER_PEND:
        if (p->profile.caps & KFD_DEFER_LOWER) {
            op->phase = KFD_WAIT_LOWER;
            return KFD_OK;
        }
        break;
    default:
        break;
    }
    /* A bad send result is NOT evidence that the lower I/O is quiescent. */
    return fault(op, KFD_SITE_LOWER, NULL);
}

static enum kfd_rc decide_pre(struct kfd_operation *op, enum kfd_pre decision,
                              void *context, const struct kfd_iosb *early,
                              int may_pend)
{
    const struct kfd_registration *r = op->packet->layers[op->layer].operation;
    if (!(r->pre_results & (unsigned)decision) ||
        (decision != KFD_PRE_POST && context))
        return fault(op, KFD_SITE_PRE, context);
    switch (decision) {
    case KFD_PRE_SKIP:
        return KFD_OK;
    case KFD_PRE_POST:
        subscribe(op, context);
        return KFD_OK;
    case KFD_PRE_COMPLETE:
        if (!early || early->status == KFD_STATUS_PENDING)
            break;
        op->outcome.final = *early;
        return unwind(op); /* no lower; only posts strictly above this pre */
    case KFD_PRE_PEND:
        if (may_pend) {
            op->phase = KFD_WAIT_PRE;
            return KFD_OK;
        }
        break;
    default:
        break;
    }
    return fault(op, KFD_SITE_PRE, context);
}

static enum kfd_rc descend(struct kfd_operation *op)
{
    const struct kfd_packet *p = op->packet;
    while (op->next < p->count) {
        const struct kfd_binding *b = &p->layers[op->next];
        enum kfd_pre decision;
        enum kfd_rc rc;
        struct kfd_iosb early = { KFD_STATUS_PENDING, 0 };
        void *context = NULL;
        op->layer = op->next++;
        if (!b->operation->pre) {
            subscribe(op, NULL); /* registered post-only */
            continue;
        }
        ++op->ticket.turn;
        decision = b->operation->pre(b->binding, p->request, &op->ticket,
                                      &early, &context);
        rc = decide_pre(op, decision, context, &early, 1);
        if (op->phase != KFD_RUNNING)
            return rc;
    }
    return send_lower(op);
}

enum kfd_rc kfd_start(struct kfd_operation *op)
{
    if (!op)
        return KFD_E_ARGUMENT;
    if (op->phase != KFD_READY)
        return KFD_E_STATE;
    op->phase = KFD_RUNNING;
    return descend(op);
}

enum kfd_rc kfd_resume_pre(struct kfd_operation *op, struct kfd_ticket t,
                           enum kfd_pre decision, void *context,
                           const struct kfd_iosb *early)
{
    enum kfd_rc rc = claim(op, KFD_WAIT_PRE, t);
    if (rc != KFD_OK)
        return rc;
    op->phase = KFD_RUNNING;
    if (early && decision != KFD_PRE_COMPLETE)
        return fault(op, KFD_SITE_PRE, context);
    rc = decide_pre(op, decision, context, early, 0);
    return op->phase == KFD_RUNNING ? descend(op) : rc;
}

enum kfd_rc kfd_complete_lower(struct kfd_operation *op, struct kfd_ticket t,
                               const struct kfd_iosb *completed)
{
    enum kfd_rc rc = claim(op, KFD_WAIT_LOWER, t);
    if (rc != KFD_OK)
        return rc;
    if (!completed)
        return KFD_E_ARGUMENT;
    op->phase = KFD_RUNNING;
    return settled_lower(op, completed);
}

enum kfd_rc kfd_resume_post(struct kfd_operation *op, struct kfd_ticket t,
                            const struct kfd_iosb *completed)
{
    enum kfd_rc rc = claim(op, KFD_WAIT_POST, t);
    if (rc != KFD_OK)
        return rc;
    if (!completed)
        return KFD_E_ARGUMENT;
    op->phase = KFD_RUNNING;
    if (completed->status == KFD_STATUS_PENDING)
        return fault(op, KFD_SITE_POST, NULL);
    op->outcome.final = *completed;
    return unwind(op);
}

enum kfd_rc kfd_recover_fault(struct kfd_operation *op, struct kfd_ticket t,
                              const struct kfd_iosb *actual_lower)
{
    enum kfd_rc rc = claim(op, KFD_FAULTED, t);
    if (rc != KFD_OK)
        return rc;
    if (actual_lower) {
        if (op->fault_site != KFD_SITE_LOWER ||
            actual_lower->status == KFD_STATUS_PENDING)
            return KFD_E_ARGUMENT;
        op->outcome.lower = *actual_lower;
        op->outcome.has_lower = 1;
    }
    op->unclaimed_context = NULL;
    op->phase = KFD_RUNNING;
    return unwind(op);
}
