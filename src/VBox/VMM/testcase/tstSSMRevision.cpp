/* $Id$ */
/** @file
 * Saved-state revision and header validation tests.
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

#include <VBox/vmm/ssm.h>
#include <VBox/vmm/vmm.h>
#include <VBox/version.h>
#include <VBox/err.h>
#include <iprt/crc.h>
#include <iprt/file.h>
#include <iprt/path.h>
#include <iprt/string.h>
#include <iprt/test.h>

/** @page pg_tst_ssm_revision Local saved-state round trips and version rejection. */

/** Writes a version-2 header with a valid header CRC for negative parser tests. */
static void tstSSMWriteHeader(const char *pszPath, uint8_t *pbHeader)
{
    /* The version-2 format has a fixed 64-byte header and CRC at byte 60. */
    uint32_t uCrc = 0;
    memcpy(pbHeader + 60, &uCrc, sizeof(uCrc));
    uCrc = RTCrc32(pbHeader, 64);
    memcpy(pbHeader + 60, &uCrc, sizeof(uCrc));
    RTFILE hFile = NIL_RTFILE;
    RTTESTI_CHECK_RC_RETV(RTFileOpen(&hFile, pszPath, RTFILE_O_OPEN | RTFILE_O_WRITE | RTFILE_O_DENY_NONE), VINF_SUCCESS);
    RTTESTI_CHECK_RC(RTFileWriteAt(hFile, 0, pbHeader, 64, NULL), VINF_SUCCESS);
    RTFileClose(hFile);
}

int main(int argc, char **argv)
{
    RTTEST hTest;
    int vrc = RTTestInitAndCreate("tstSSMRevision", &hTest);
    if (RT_FAILURE(vrc))
        return vrc;
    RTTestBanner(hTest);
    RTTestISub("Saved-state round trip and revision-zero version bounds");
    char szPath[RTPATH_MAX];
    RTTESTI_CHECK_RC_RET(RTPathTemp(szPath, sizeof(szPath)), VINF_SUCCESS, RTTestSummaryAndDestroy(hTest));
    RTTESTI_CHECK_RC_RET(RTPathAppend(szPath, sizeof(szPath), "tstSSMRevision-XXXXXX"), VINF_SUCCESS,
                        RTTestSummaryAndDestroy(hTest));
    RTTESTI_CHECK_RC_RET(RTFileCreateTemp(szPath, 0600), VINF_SUCCESS, RTTestSummaryAndDestroy(hTest));
    PSSMHANDLE pSSM = NULL;
    vrc = SSMR3Open(szPath, NULL, NULL, SSM_OPEN_F_FOR_WRITING, &pSSM);
    RTTESTI_CHECK_RC(vrc, VINF_SUCCESS);
    if (RT_SUCCESS(vrc))
    {
        RTTESTI_CHECK_RC(SSMR3WriteFileHeader(pSSM, 1), VINF_SUCCESS);
        RTTESTI_CHECK_RC(SSMR3WriteUnitBegin(pSSM, "RevisionTest", 1, 0), VINF_SUCCESS);
        RTTESTI_CHECK_RC(SSMR3PutU32(pSSM, UINT32_C(0x12345678)), VINF_SUCCESS);
        RTTESTI_CHECK_RC(SSMR3WriteUnitComplete(pSSM), VINF_SUCCESS);
        RTTESTI_CHECK_RC(SSMR3WriteFileFooter(pSSM), VINF_SUCCESS);
        RTTESTI_CHECK_RC(SSMR3Close(pSSM), VINF_SUCCESS);
        RTTESTI_CHECK_RC(SSMR3ValidateFile(szPath, NULL, NULL, true), VINF_SUCCESS);
        vrc = SSMR3Open(szPath, NULL, NULL, 0, &pSSM);
        RTTESTI_CHECK_RC(vrc, VINF_SUCCESS);
        if (RT_SUCCESS(vrc))
        {
            uint32_t uVersion = 0;
            uint32_t uValue = 0;
            RTTESTI_CHECK_RC(SSMR3Seek(pSSM, "RevisionTest", 0, &uVersion), VINF_SUCCESS);
            RTTESTI_CHECK(uVersion == 1);
            RTTESTI_CHECK_RC(SSMR3GetU32(pSSM, &uValue), VINF_SUCCESS);
            RTTESTI_CHECK(uValue == UINT32_C(0x12345678));
            RTTESTI_CHECK_RC(SSMR3Close(pSSM), VINF_SUCCESS);
        }

        uint8_t abHeader[64];
        RTFILE hFile = NIL_RTFILE;
        vrc = RTFileOpen(&hFile, szPath, RTFILE_O_OPEN | RTFILE_O_READ | RTFILE_O_DENY_NONE);
        RTTESTI_CHECK_RC(vrc, VINF_SUCCESS);
        if (RT_SUCCESS(vrc))
        {
            RTTESTI_CHECK_RC(RTFileReadAt(hFile, 0, abHeader, sizeof(abHeader), NULL), VINF_SUCCESS);
            RTFileClose(hFile);
            RTTESTI_CHECK(!memcmp(abHeader, "\177VirtualBox SavedState V2.0\n", sizeof("\177VirtualBox SavedState V2.0\n") - 1));
            uint32_t const uZero = 0;
            uint32_t const uOtherBuild = VBOX_VERSION_BUILD + 1;
            memcpy(abHeader + 40, &uZero, sizeof(uZero));
            memcpy(abHeader + 36, &uOtherBuild, sizeof(uOtherBuild));
            tstSSMWriteHeader(szPath, abHeader);
            RTTESTI_CHECK_RC(SSMR3ValidateFile(szPath, NULL, NULL, false), VERR_SSM_INTEGRITY_VBOX_VERSION);
            uint32_t const uCurrentBuild = VBOX_VERSION_BUILD;
            memcpy(abHeader + 36, &uCurrentBuild, sizeof(uCurrentBuild));
            tstSSMWriteHeader(szPath, abHeader);
            RTTESTI_CHECK_RC(SSMR3ValidateFile(szPath, NULL, NULL, false),
                             VMMGetSvnRev() == 0 ? VINF_SUCCESS : VERR_SSM_INTEGRITY_VBOX_VERSION);
            if (VMMGetSvnRev() == 0)
            {
                /* Header CRC success must not suppress the full stream CRC check. */
                abHeader[48] ^= 2; /* Change the advertised unit count from one to three. */
                tstSSMWriteHeader(szPath, abHeader);
                RTTESTI_CHECK_RC(SSMR3ValidateFile(szPath, NULL, NULL, false), VINF_SUCCESS);
                RTTESTI_CHECK(RT_FAILURE(SSMR3ValidateFile(szPath, NULL, NULL, true)));
            }
        }
    }
    RTFileDelete(szPath);
    if (argc == 2)
    {
        RTTestISub("Read-only validation of the supplied saved state");
        RTTESTI_CHECK_RC(SSMR3ValidateFile(argv[1], NULL, NULL, true), VINF_SUCCESS);
    }
    return RTTestSummaryAndDestroy(hTest);
}
