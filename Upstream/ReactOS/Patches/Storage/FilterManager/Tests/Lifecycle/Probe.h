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
#define MODEL_PASSIVE 0
#define MODEL_APC 1
static __declspec(thread) ULONG ModelIrql;
static __declspec(thread) BOOLEAN ModelUnregister;
static BOOLEAN UseActualLoadTail;
static VOID CompleteModelLoad(PDRIVER_OBJECT);
static VOID ProbeWait(PKEVENT, int, int, BOOLEAN, PVOID);
static VOID ProbeSignal(PKEVENT);
static VOID ProbeFree(PVOID, ULONG);
static VOID ProbeDriverReference(PVOID, BOOLEAN);
static VOID ProbeFlagOp(PLONG, BOOLEAN, LONG, LONG);

#undef PAGED_CODE
#define PAGED_CODE() ASSERT(ModelIrql <= MODEL_APC)
#include "driver-flags.inc"
