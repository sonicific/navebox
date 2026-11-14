/* $Id$ */
/** @file
 * TM execution-accounting regression tests.
 */

/*
 * Copyright (C) 2026 Oracle and/or its affiliates.
 *
 * This file is part of VirtualBox base platform packages, as
 * available from https://www.virtualbox.org.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation, in version 3 of the
 * License.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <https://www.gnu.org/licenses>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#include <VBox/vmm/tm.h>
#include <VBox/vmm/nem.h>
#include "TMInternal.h"
#include "NEMInternal.h"
#include <VBox/vmm/vmcc.h>
#include <VBox/sup.h>
#include <iprt/time.h>
#include <iprt/errcore.h>
#include <iprt/mem.h>
#include <iprt/test.h>

/** @page pg_tst_tm_execution Accounting for native execution calls with long host waits. */

/** Exercises the real notification pair using private, single-threaded VM/CPU fixtures. */
static void tstTMExecutionAccounting(PVM pVM, PVMCPU pVCpu)
{
#if defined(VBOX_WITH_NATIVE_NEM) && !defined(VBOX_WITHOUT_NS_ACCOUNTING)
    uint8_t const bSavedEngine = pVM->bMainExecutionEngine;
    bool const fSavedTied = pVM->tm.s.fTSCTiedToExecution;
    bool const fSavedUpdate = pVCpu->tm.s.fUpdateStats;
    bool const fSavedExecuting = pVCpu->tm.s.fExecuting;
    uint64_t const cSavedNs = pVCpu->tm.s.cNsExecuting;
    uint64_t const cSavedPeriods = pVCpu->tm.s.cPeriodsExecuting;
    uint64_t const uSavedTsc = pVCpu->tm.s.uTscStartExecuting;
    uint32_t const uSavedGeneration = pVCpu->tm.s.uTimesGen;
# if defined(RT_OS_WINDOWS) && defined(VBOX_VMM_TARGET_X86)
    bool const fSavedLocalApic = pVM->nem.s.fLocalApicEmulation;
    pVM->nem.s.fLocalApicEmulation = false;
# endif
    VM_SET_MAIN_EXECUTION_ENGINE(pVM, VM_EXEC_ENGINE_NATIVE_API);
    pVM->tm.s.fTSCTiedToExecution = false;
    pVCpu->tm.s.fUpdateStats = false;
# if defined(RT_OS_WINDOWS) && defined(VBOX_VMM_TARGET_X86)
    RTTESTI_CHECK(!NEMR3NeedSpecialWaitMethod(pVM));
# endif
    uint64_t const uCpuHz = g_pSUPGlobalInfoPage ? SUPGetCpuHzFromGip(g_pSUPGlobalInfoPage)
                                              : pVM->tm.s.cTSCTicksPerSecondHost;
    RTTESTI_CHECK(uCpuHz > 0);
    if (uCpuHz)
    {
        const struct { uint64_t cTicks; uint64_t cNs; } aIntervals[] =
        {
            { uCpuHz / 1000, RT_NS_1MS },
            { uCpuHz * 4, RT_NS_1SEC * UINT64_C(4) },
            { uCpuHz * 5, RT_NS_1SEC * UINT64_C(5) },
            { uCpuHz * 12, RT_NS_1SEC * UINT64_C(12) }
        };
        for (const auto &interval : aIntervals)
        {
            uint64_t const cBefore = pVCpu->tm.s.cNsExecuting;
            uint64_t const cPeriodsBefore = pVCpu->tm.s.cPeriodsExecuting;
            TMNotifyStartOfExecution(pVM, pVCpu);
            RTTESTI_CHECK(pVCpu->tm.s.fExecuting);
            uint64_t const uExitTsc = pVCpu->tm.s.uTscStartExecuting + SUPGetTscDelta(g_pSUPGlobalInfoPage) + interval.cTicks;
            TMNotifyEndOfExecution(pVM, pVCpu, uExitTsc);
            uint64_t const cDelta = pVCpu->tm.s.cNsExecuting - cBefore;
            uint64_t const cExpected = interval.cNs;
            RTTESTI_CHECK(cDelta + 100 >= cExpected && cDelta <= cExpected + 100);
            RTTESTI_CHECK(!pVCpu->tm.s.fExecuting && pVCpu->tm.s.cPeriodsExecuting == cPeriodsBefore + 1);
            RTTESTI_CHECK(!(pVCpu->tm.s.uTimesGen & 1));
        }
    }
    VM_SET_MAIN_EXECUTION_ENGINE(pVM, bSavedEngine);
    pVM->tm.s.fTSCTiedToExecution = fSavedTied;
    pVCpu->tm.s.fUpdateStats = fSavedUpdate;
    pVCpu->tm.s.fExecuting = fSavedExecuting;
    pVCpu->tm.s.cNsExecuting = cSavedNs;
    pVCpu->tm.s.cPeriodsExecuting = cSavedPeriods;
    pVCpu->tm.s.uTscStartExecuting = uSavedTsc;
    pVCpu->tm.s.uTimesGen = uSavedGeneration;
# if defined(RT_OS_WINDOWS) && defined(VBOX_VMM_TARGET_X86)
    pVM->nem.s.fLocalApicEmulation = fSavedLocalApic;
# endif
#else
    RT_NOREF(pVM, pVCpu);
#endif
}

int main(int argc, char **argv)
{
    RT_NOREF(argc, argv);
    RTTEST hTest;
    const int vrc = RTTestInitAndCreate("tstTMAccounting", &hTest);
    if (RT_FAILURE(vrc))
        return vrc;
    RTTestBanner(hTest);
    RTTestISub("NEM execution accounting with native APIC and long waits");
    PVM pVM = (PVM)RTMemPageAllocZ(sizeof(*pVM));
    PVMCPU pVCpu = (PVMCPU)RTMemPageAllocZ(sizeof(*pVCpu));
    RTTESTI_CHECK(pVM && pVCpu);
    if (pVM && pVCpu)
    {
        pVM->tm.s.cTSCTicksPerSecondHost = UINT64_C(3000000000);
        tstTMExecutionAccounting(pVM, pVCpu);
    }
    if (pVCpu)
        RTMemPageFree(pVCpu, sizeof(*pVCpu));
    if (pVM)
        RTMemPageFree(pVM, sizeof(*pVM));
    return RTTestSummaryAndDestroy(hTest);
}
