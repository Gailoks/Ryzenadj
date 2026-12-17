/* SPDX-License-Identifier: GPL-2.0
 * Hardware-free API tests for the Ryzen 7 260 (Hawk Point) PM-table getters.
 *
 * These tests construct a fake PM table buffer in memory and point a real
 * ryzen_access struct at it, then exercise the actual getter code in lib/api.c
 * with no AMD hardware and no kernel module. They verify:
 *   - offset correctness for the 0x004C0009 schema (task 5.1 / 5.4)
 *   - per-core getter mapping + core>7 bounds (task 9.2)
 *   - table bounds-check in _read_float_value (task 9.1)
 *   - NaN handling for fields that do not exist (StapmTimeConst)
 *   - correct behaviour for unknown PM-table versions
 */

#ifndef _LIBRYZENADJ_INTERNAL
#define _LIBRYZENADJ_INTERNAL
#endif
#include <stddef.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <stdio.h>

#include "ryzenadj.h"
#include "ryzenadj_priv.h"

/* ---- tiny test harness ---- */
static int g_fail = 0, g_pass = 0;
#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("  FAIL: %s (line %d)\n", msg, __LINE__); } \
} while (0)

/* Build a ryzen_access pointing at a fake table of `table_size_bytes` bytes. */
static ryzen_access make_ry(uint32_t ver, size_t table_size_bytes) {
    struct _ryzen_access *ry = calloc(1, sizeof(*ry));
    ry->family = FAM_HAWKPOINT;
    ry->bios_if_ver = 18;
    ry->table_ver = ver;
    ry->table_size = table_size_bytes;
    ry->table_values = calloc(table_size_bytes / 4, sizeof(float));
    return (ryzen_access)ry;
}

static float *F(ryzen_access ry, uint32_t off) {
    return ry->table_values + off / 4;
}

int main(void) {
    printf("== pm_api_tests: 0x004C0009 schema ==\n");

    ryzen_access ry = make_ry(0x004C0009, 0xB00); /* 2816 bytes */

    /* Populate the fields the getters read for this schema. */
    *F(ry, 0x0000) = 60.0f;  /* STAPM LIMIT */
    *F(ry, 0x0004) = 7.5f;   /* STAPM VALUE */
    *F(ry, 0x0008) = 60.0f;  /* PPT LIMIT FAST */
    *F(ry, 0x000C) = 8.1f;   /* PPT VALUE FAST */
    *F(ry, 0x0010) = 30.0f;  /* PPT LIMIT SLOW */
    *F(ry, 0x0014) = 6.9f;   /* PPT VALUE SLOW */
    *F(ry, 0x0018) = 54.0f;  /* APU SLOW LIMIT */
    *F(ry, 0x0040) = 95.0f;  /* THM LIMIT CORE */
    *F(ry, 0x07D8) = 30.0f;  /* SLOW PPT TIME CONST (the real slot) */
    *F(ry, 0x0918) = 27.5f;  /* old WRONG StapmTimeConst slot (DYN, ignore) */
    *F(ry, 0x091C) = 36.4f;  /* old WRONG SlowPPTTimeConst slot (DYN, ignore) */

    /* per-core arrays: 8 entries, base 0x804 power, 0x824 volt, 0x844 temp, 0x8A4 clock */
    for (int i = 0; i < 8; i++) {
        F(ry, 0x804)[i] = 1.0f + i;      /* power */
        F(ry, 0x824)[i] = 0.70f;         /* voltage */
        F(ry, 0x844)[i] = 40.0f + i;     /* temp */
        F(ry, 0x8A4)[i] = 1.5f + i / 10.0f; /* clock GHz */
    }

    /* --- limits / values (offset correctness) --- */
    CHECK(fabs(get_stapm_limit(ry) - 60.0f) < 1e-3, "get_stapm_limit -> 0x0000 = 60");
    CHECK(fabs(get_stapm_value(ry) - 7.5f) < 1e-3, "get_stapm_value -> 0x0004");
    CHECK(fabs(get_fast_limit(ry) - 60.0f) < 1e-3, "get_fast_limit -> 0x0008 = 60");
    CHECK(fabs(get_fast_value(ry) - 8.1f) < 1e-3, "get_fast_value -> 0x000C");
    CHECK(fabs(get_slow_limit(ry) - 30.0f) < 1e-3, "get_slow_limit -> 0x0010 = 30");
    CHECK(fabs(get_slow_value(ry) - 6.9f) < 1e-3, "get_slow_value -> 0x0014");
    CHECK(fabs(get_apu_slow_limit(ry) - 54.0f) < 1e-3, "get_apu_slow_limit -> 0x0018 = 54");
    CHECK(fabs(get_tctl_temp(ry) - 95.0f) < 1e-3, "get_tctl_temp -> 0x0040 = 95");

    /* --- task 5.1 / 5.4: time-constant getters --- */
    CHECK(fabs(get_slow_time(ry) - 30.0f) < 1e-3, "get_slow_time -> 0x07D8 = 30 (real slot)");
    /* The getter must NOT read the old wrong DYN slot 0x91C (36.4). */
    CHECK(fabs(get_slow_time(ry) - 36.4f) > 1e-3, "get_slow_time ignores old 0x91C DYN value");
    /* StapmTimeConst has no field in this schema -> must be NaN, not 27.5. */
    CHECK(isnan(get_stapm_time(ry)), "get_stapm_time -> NaN (no StapmTime field)");

    /* --- per-core getters (task 9.2) --- */
    CHECK(fabs(get_core_power(ry, 0) - 1.0f) < 1e-3, "get_core_power(0) -> 0x804[0] = 1.0");
    CHECK(fabs(get_core_power(ry, 7) - 8.0f) < 1e-3, "get_core_power(7) -> 0x804[7] = 8.0");
    CHECK(fabs(get_core_volt(ry, 3) - 0.70f) < 1e-3, "get_core_volt(3) -> 0x824[3]");
    CHECK(fabs(get_core_temp(ry, 2) - 42.0f) < 1e-3, "get_core_temp(2) -> 0x844[2] = 42");
    CHECK(fabs(get_core_clk(ry, 1) - 1.6f) < 1e-3, "get_core_clk(1) -> 0x8A4[1] = 1.6");

    /* --- bounds: core>7 must be NaN (identity mapping is 8 physical cores) --- */
    CHECK(isnan(get_core_power(ry, 8)), "get_core_power(8) -> NaN (only 8 physical cores)");
    CHECK(isnan(get_core_clk(ry, 15)), "get_core_clk(15) -> NaN");
    CHECK(isnan(get_core_volt(ry, 8)), "get_core_volt(8) -> NaN");

    /* --- table bounds-check (task 9.1): offset past end -> NaN --- */
    /* A 16-byte table (4 floats) is too small to hold the slow-limit field
     * at byte offset 0x0010, but large enough for the STAPM limit at 0x0000. */
    printf("-- table bounds-check --\n");
    ryzen_access ry_small = make_ry(0x004C0009, 0x10);
    ry_small->table_values[0] = 60.0f; /* STAPM LIMIT within the 4 valid floats */
    CHECK(fabs(get_stapm_limit(ry_small) - 60.0f) < 1e-3,
          "bounds: in-range offset 0x0000 reads 60");
    CHECK(isnan(get_slow_limit(ry_small)),
          "bounds: offset 0x0010 beyond 16-byte table -> NaN");
    free(((struct _ryzen_access *)ry_small)->table_values);
    free(ry_small);

    /* --- unknown PM-table version: version-gated getters return NaN, no crash --- */
    /* The limit/value getters are version-agnostic (fixed offsets); only the
     * time-constant and per-core getters switch on table_ver. */
    printf("-- unknown table version --\n");
    ryzen_access ry2 = make_ry(0x12345678, 0xB00);
    CHECK(isnan(get_core_clk(ry2, 0)), "unknown table: get_core_clk -> NaN (no crash)");
    CHECK(isnan(get_slow_time(ry2)), "unknown table: get_slow_time -> NaN");
    CHECK(isnan(get_stapm_time(ry2)), "unknown table: get_stapm_time -> NaN");
    free(((struct _ryzen_access *)ry2)->table_values);
    free(ry2);

    ry->family = FAM_PHOENIX;
    CHECK(isnan(get_slow_time(ry)), "0x004C0009 slow-time requires a Hawk Point CPU");
    CHECK(isnan(get_fast_limit(ry)), "0x004C0009 Fast PPT requires a Hawk Point CPU");
    CHECK(isnan(get_core_clk(ry, 0)), "0x004C0009 per-core mapping requires a Hawk Point CPU");

    free(ry->table_values);
    free(ry);

    printf("\n== pm_api_tests: %d passed, %d failed ==\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
