/* Copyright (c) 2026 Kundows contributors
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
#include <fltKernel.h>

/* A call without a WDK declaration is a failure in our code. Downlevel
 * targets in some kits have an unrelated warning inside ntifs.h itself. */
#pragma warning(error: 4013)

/* Link-only public header consumer. The caller supplies an initialized lock.
 * The file has no driver entry point and is never loaded by the test. */
__declspec(dllexport)
_IRQL_requires_max_(APC_LEVEL)
VOID FLTAPI
Pairs(_Inout_ PEX_PUSH_LOCK Lock)
{
#ifdef EXPLICIT_FLAGS
    static const ULONG Modes[] = {0, FLT_PUSH_LOCK_ENABLE_AUTO_BOOST,
                                  FLT_PUSH_LOCK_DISABLE_AUTO_BOOST,
                                  FLT_PUSH_LOCK_ENABLE_AUTO_BOOST | FLT_PUSH_LOCK_DISABLE_AUTO_BOOST};
    ULONG i;
    C_ASSERT(sizeof(ULONG) == 4);
    C_ASSERT(FLT_PUSH_LOCK_ENABLE_AUTO_BOOST == 1);
    C_ASSERT(FLT_PUSH_LOCK_DISABLE_AUTO_BOOST == 2);
    C_ASSERT(FLT_PUSH_LOCK_VALID_FLAGS == 3);

    for (i = 0; i < RTL_NUMBER_OF(Modes); ++i)
    {
        FltAcquirePushLockSharedEx(Lock, Modes[i]);
        FltReleasePushLockEx(Lock, Modes[i]);
        FltAcquirePushLockExclusiveEx(Lock, Modes[i]);
        FltReleasePushLockEx(Lock, Modes[i]);
    }
#else
    FltAcquirePushLockShared(Lock);
    FltReleasePushLock(Lock);
    FltAcquirePushLockExclusive(Lock);
    FltReleasePushLock(Lock);
#endif
}
