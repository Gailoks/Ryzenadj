// SPDX-License-Identifier: LGPL
/* Copyright (C) 2020 Jiaxun Yang <jiaxun.yang@flygoat.com> */
/* RyzenAdj CPU ID stuff */

#include "ryzenadj.h"

#include <string.h>

#if defined(__GNUC__)
#include <cpuid.h>
#elif defined (_WIN32)
#include <intrin.h>
#endif

#define CPUID_VENDOR_AMD          "AuthenticAMD"

static void getcpuid(unsigned int CPUInfo[4], unsigned int InfoType)
{
#if defined(__GNUC__)
    __cpuid(InfoType, CPUInfo[0],CPUInfo[1],CPUInfo[2],CPUInfo[3]);
#elif defined(_WIN32)
    __cpuid((int*)(void*)CPUInfo, (int)InfoType);
#endif
}

enum ryzen_family cpuid_get_family(void)
{
    uint32_t regs[4];
    int family, model;
    char vendor[12];

    getcpuid(regs, 0);

    memcpy(vendor, &regs[1], 4);
    memcpy(vendor + 4, &regs[3], 4);
    memcpy(vendor + 8, &regs[2], 4);

    if (memcmp(vendor, CPUID_VENDOR_AMD, sizeof(vendor))) {
        fprintf(stderr, "Not an AMD processor\n");
        return FAM_UNKNOWN;
    }

    getcpuid(regs, 1);

    family = ((regs[0] >> 8) & 0xf) + ((regs[0] >> 20) & 0xff);
    model = ((regs[0] >> 4) & 0xf) | ((regs[0] >> 12) & 0xf0);

    switch (family) {
    case 0x17: /* Zen, Zen+, Zen2 */
        switch (model) {
        case 17:
            return FAM_RAVEN;
        case 24:
            return FAM_PICASSO;
        case 32:
            return FAM_DALI;
        case 96:
            return FAM_RENOIR;
        case 104:
            return FAM_LUCIENNE;
        case 144:
        case 145:
            return FAM_VANGOGH;
        case 160:
            return FAM_MENDOCINO;
        default:
            fprintf(stderr, "Fam%xh: unsupported model %d\n", family, model);
            break;
        };
        break;

    case 0x19: /* Zen3, Zen4 */
        switch (model) {
        case 80:
            return FAM_CEZANNE;
        case 64:
        case 68:
            return FAM_REMBRANDT;
        case 97:
            return FAM_DRAGONRANGE;
        case 116:
        case 120:
            return FAM_PHOENIX;
        case 117:
            return FAM_HAWKPOINT;
        default:
            fprintf(stderr, "Fam%xh: unsupported model %d\n", family, model);
            break;
        };
        break;
    case 0x1A: /* Zen5, Zen6 */
        switch (model) {
        case 32:
        case 36:
            return FAM_STRIXPOINT;
        case 68:
            return FAM_FIRERANGE;
        case 96:
            return FAM_KRACKANPOINT;
        case 112:
            return FAM_STRIXHALO;
        default:
            fprintf(stderr, "Fam%xh: unsupported model %d\n", family, model);
            break;
        }
        break;

    default:
        fprintf(stderr, "Unsupported family: %xh\n", family);
        break;
    }

    fprintf(stderr, "Only Ryzen Mobile Series are supported\n");
    return FAM_UNKNOWN;
}
