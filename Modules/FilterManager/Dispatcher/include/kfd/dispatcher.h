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

#ifndef KFD_DISPATCHER_H
#define KFD_DISPATCHER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Source protocol between the dispatcher and its provider; NOT a WDK ABI.
 * See README.md for serialization, handoff and teardown preconditions. */
#define KFD_VERSION 1u
#define KFD_MAX_LAYERS 64u
#define KFD_STATUS_PENDING UINT32_C(0x00000103)
#define KFD_STATUS_PROTOCOL_ERROR UINT32_C(0xc0000184) /* INVALID_DEVICE_STATE */

enum kfd_rc {
    KFD_OK = 0, KFD_E_ARGUMENT, KFD_E_UNSUPPORTED, KFD_E_LIMIT,
    KFD_E_CLOSED, KFD_E_STATE, KFD_E_TICKET, KFD_E_PROTOCOL
};

/* These are protocol tags, not native MajorFunction/Flags values. */
enum kfd_major { KFD_CREATE = 1, KFD_READ, KFD_WRITE, KFD_SET_INFORMATION };
enum kfd_path { KFD_OTHER_PATH = 0, KFD_ORDINARY_IRP = 1 };
enum kfd_cap { KFD_DEFER_PRE = 1u, KFD_DEFER_LOWER = 2u, KFD_DEFER_POST = 4u };

struct kfd_profile {
    unsigned version;
    enum kfd_path path;
    enum kfd_major major;
    unsigned caps; /* what the adapter can actually deliver for this class */
};

struct kfd_iosb {
    uint32_t status;       /* bit pattern, not a dispatch return or a boolean */
    uintptr_t information;
};

struct kfd_outcome {
    struct kfd_iosb final;
    struct kfd_iosb lower; /* original, unmodified; meaningful iff has_lower */
    unsigned has_lower;
    unsigned protocol_fault;
};

/* Zero-init a fresh gate. Only admit/stop/drained/retire access its counters;
 * serialize those calls with the same short provider gate lock. */
struct kfd_gate {
    uint64_t issued;
    size_t active;
    unsigned closed;
};

/* Copy by value before queuing work. A ticket identifies a turn, NOT a ref. */
struct kfd_ticket {
    const struct kfd_gate *gate;
    uint64_t request_id;
    unsigned turn;
};

/* Exactly one tag per reply. Bitwise OR is only for registration masks.
 * OTHER in a mask explicitly rejects the registration, e.g. when the native
 * pre may return SYNCHRONIZE. Map unknown replies to OTHER, never to SKIP. */
enum kfd_pre { KFD_PRE_SKIP = 1u, KFD_PRE_POST = 2u, KFD_PRE_COMPLETE = 4u,
               KFD_PRE_PEND = 8u, KFD_PRE_OTHER = 16u };
enum kfd_lower { KFD_LOWER_DONE = 1u, KFD_LOWER_PEND = 2u, KFD_LOWER_OTHER = 4u };
enum kfd_post { KFD_POST_DONE = 1u, KFD_POST_PEND = 2u, KFD_POST_OTHER = 4u };

/* Only request/binding and a properly transferred completion context may
 * outlive a call. Never retain pointers to ticket, iosb, context slot or
 * outcome. Native callbacks go through provider thunks, not function casts. */
typedef enum kfd_pre (*kfd_pre_fn)(void *binding, void *request,
                                    const struct kfd_ticket *ticket,
                                    struct kfd_iosb *early, void **post_context);
typedef enum kfd_post (*kfd_post_fn)(void *binding, void *request,
                                      const struct kfd_ticket *ticket,
                                      void *post_context, struct kfd_iosb *io);
typedef enum kfd_lower (*kfd_lower_fn)(void *request,
                                        const struct kfd_ticket *ticket,
                                        struct kfd_iosb *completed);
typedef void (*kfd_finish_fn)(void *request, const struct kfd_outcome *outcome);
typedef void (*kfd_put_fn)(void *lease);

struct kfd_registration {
    enum kfd_major major;
    unsigned flags;           /* v1 requires zero operation registration flags */
    unsigned pre_results;     /* every possible pre and resumed-pre decision */
    unsigned post_results;    /* zero iff there is no post */
    kfd_pre_fn pre;           /* NULL with registered post: post-only */
    kfd_post_fn post;
};

struct kfd_binding {
    void *binding;            /* provider's instance + related-object binding */
    const struct kfd_registration *operation;
};

struct kfd_packet {
    struct kfd_profile profile;
    const struct kfd_binding *layers; /* complete admitted snapshot, high first */
    size_t count;
    void *request; /* stable CBD/IOPB, requestor provenance and lower I/O handle */
    void *lease;   /* pins packet, request, edge, instances AND callback code */
    kfd_lower_fn lower;
    kfd_finish_fn finish;
    kfd_put_fn put;
};

/* Caller-owned persistent workspace. One slot per possible subscribed post. */
struct kfd_frame {
    size_t layer;
    void *context;
};

enum kfd_phase {
    KFD_NEW = 0, KFD_READY, KFD_RUNNING, KFD_WAIT_PRE, KFD_WAIT_LOWER,
    KFD_WAIT_POST, KFD_FAULTED, KFD_DELIVERED, KFD_RETIRED
};
enum kfd_site { KFD_SITE_NONE = 0, KFD_SITE_PRE, KFD_SITE_LOWER, KFD_SITE_POST };

/* Zero-init once before admission. The pump/event references pin this storage
 * independently of packet.put, through retire. Never copy or edit when live.
 * The exclusive owner may inspect phase, ticket, outcome, fault_site, layer
 * (only for pre/post) and unclaimed_context (only for a faulted pre). */
struct kfd_operation {
    enum kfd_phase phase;
    struct kfd_ticket ticket;
    struct kfd_outcome outcome;
    enum kfd_site fault_site;
    void *unclaimed_context; /* observed, NOT transferred to a post; see recovery */
    size_t layer;
    const struct kfd_packet *packet;
    struct kfd_frame *frames;
    size_t next;
    size_t depth;
};

/* At registration, before publishing ANY of the filter's operations. */
enum kfd_rc kfd_negotiate(const struct kfd_profile *profile,
                          const struct kfd_registration *registration);

/* No hooks under gate lock. Only KFD_OK moves the one pre-acquired lease to
 * the operation. No truncation, allocation or partial acceptance. */
enum kfd_rc kfd_admit(struct kfd_gate *gate, struct kfd_operation *op,
                      const struct kfd_packet *packet,
                      struct kfd_frame *frames, size_t capacity);
void kfd_stop(struct kfd_gate *gate);
int kfd_drained(const struct kfd_gate *gate); /* closed && last owner retired */
enum kfd_rc kfd_retire(struct kfd_gate *gate, struct kfd_operation *op);

/* Run with exclusive logical ownership of op, NO lock held across hooks.
 * KFD_OK consumes the call; inspect phase for wait vs delivery. E_TICKET or
 * E_STATE is a non-owner: no effect. E_PROTOCOL parks the lease at FAULTED. */
enum kfd_rc kfd_start(struct kfd_operation *op);
enum kfd_rc kfd_resume_pre(struct kfd_operation *op, struct kfd_ticket ticket,
                           enum kfd_pre decision, void *post_context,
                           const struct kfd_iosb *early); /* only for COMPLETE */
enum kfd_rc kfd_complete_lower(struct kfd_operation *op, struct kfd_ticket ticket,
                               const struct kfd_iosb *completed);
enum kfd_rc kfd_resume_post(struct kfd_operation *op, struct kfd_ticket ticket,
                            const struct kfd_iosb *completed);

/* Only after provider-proven handback/quiescence of the offending turn.
 * For a lower fault: supply its real final IOSB if sent, NULL only if unsent.
 * Other faults require NULL. Never retries the offender or sends new I/O. */
enum kfd_rc kfd_recover_fault(struct kfd_operation *op, struct kfd_ticket ticket,
                              const struct kfd_iosb *actual_lower);

#ifdef __cplusplus
}
#endif
#endif
