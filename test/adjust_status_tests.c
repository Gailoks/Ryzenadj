/* SPDX-License-Identifier: GPL-2.0
 * Hardware-free unit tests for lib/adjust_status.c (task 9.3 / 9.4).
 *
 * Verifies command-status classification (§9.3 labels), the JSON null-not-NaN
 * rendering of json_write_float().
 */

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <stdlib.h>
#include "adjust_status.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("  FAIL: %s (line %d)\n", msg, __LINE__); } \
} while (0)

/* Render json_write_float() output into a heap string via open_memstream. */
static char *render_json_float(float x) {
    char *buf = NULL;
    size_t len = 0;
    FILE *f = open_memstream(&buf, &len);
    json_write_float(f, x);
    fclose(f);
    return buf;
}

int main(void) {
    printf("== adjust_status_tests: classify_adjust ==\n");

    /* VERIFIED: SMU OK, readback equals requested. */
    CHECK(classify_adjust(0, 60000, 1000, 60.0f, NAN) == ADJST_VERIFIED,
          "rc=0, readback==requested -> VERIFIED");

    /* ACCEPTED_UNVERIFIED: SMU OK but no usable readback (NaN). */
    CHECK(classify_adjust(0, 60000, 1000, NAN, NAN) == ADJST_ACCEPTED_UNVERIFIED,
          "rc=0, no readback -> ACCEPTED_UNVERIFIED");
    CHECK(classify_adjust(0, UINT32_MAX, 1, 4294967296.0f, NAN) == ADJST_ACCEPTED_UNVERIFIED,
          "readback aliases adjacent requests -> ACCEPTED_UNVERIFIED");

    /* MISMATCH: SMU OK but readback differs (and not an override). */
    CHECK(classify_adjust(0, 60, 1, 30.0f, NAN) == ADJST_MISMATCH,
          "rc=0, readback 30 != requested 60 -> MISMATCH");

    /* OVERRIDDEN requires evidence that the original value matched first. */
    CHECK(classify_adjust(0, 30, 1, 60.0f, 30.0f) == ADJST_OVERRIDDEN,
          "rc=0, earlier match, later differs -> OVERRIDDEN");

    /* REJECTED: SMU returned an error code that is a rejection. */
    CHECK(classify_adjust(-4, 60, 1, NAN, NAN) == ADJST_REJECTED,
          "rc=-4 (SMU_REJECTED) -> REJECTED");

    /* UNSUPPORTED: family/SMU does not support the command. */
    CHECK(classify_adjust(-1, 60, 1, NAN, NAN) == ADJST_UNSUPPORTED,
          "rc=-1 (FAM_UNSUPPORTED) -> UNSUPPORTED");
    CHECK(classify_adjust(-3, 60, 1, NAN, NAN) == ADJST_UNSUPPORTED,
          "rc=-3 (SMU_UNSUPPORTED) -> UNSUPPORTED");

    /* UNKNOWN: other negative error. */
    CHECK(classify_adjust(-5, 60, 1, NAN, NAN) == ADJST_UNKNOWN,
          "rc=-5 (MEMORY_ACCESS) -> UNKNOWN");

    /* --- string labels (§9.3) --- */
    CHECK(strcmp(adjust_status_str(ADJST_VERIFIED), "VERIFIED") == 0, "label VERIFIED");
    CHECK(strcmp(adjust_status_str(ADJST_ACCEPTED_UNVERIFIED), "ACCEPTED_UNVERIFIED") == 0,
          "label ACCEPTED_UNVERIFIED");
    CHECK(strcmp(adjust_status_str(ADJST_REJECTED), "REJECTED") == 0, "label REJECTED");
    CHECK(strcmp(adjust_status_str(ADJST_UNSUPPORTED), "UNSUPPORTED") == 0, "label UNSUPPORTED");
    CHECK(strcmp(adjust_status_str(ADJST_MISMATCH), "MISMATCH") == 0, "label MISMATCH");
    CHECK(strcmp(adjust_status_str(ADJST_OVERRIDDEN), "OVERRIDDEN") == 0, "label OVERRIDDEN");
    CHECK(strcmp(adjust_status_str(ADJST_UNKNOWN), "UNKNOWN") == 0, "label UNKNOWN");

    /* --- json_write_float: null, not NaN/Infinity (task 9.4) --- */
    printf("-- json_write_float (null not NaN) --\n");
    char *r;
    r = render_json_float(NAN);
    CHECK(strcmp(r, "null") == 0, "NaN -> \"null\"");
    free(r);
    r = render_json_float(INFINITY);
    CHECK(strcmp(r, "null") == 0, "+Infinity -> \"null\"");
    free(r);
    r = render_json_float(-INFINITY);
    CHECK(strcmp(r, "null") == 0, "-Infinity -> \"null\"");
    free(r);
    r = render_json_float(60.0f);
    CHECK(strcmp(r, "60") == 0, "60.0 -> \"60\" (no exponent, valid JSON)");
    free(r);
    r = render_json_float(30.5f);
    CHECK(strcmp(r, "30.5") == 0, "30.5 -> \"30.5\"");
    free(r);
    r = render_json_float(5.0f);
    CHECK(strcmp(r, "5") == 0, "5.0 -> \"5\"");
    free(r);
    /* must never contain the substrings that break JSON */
    r = render_json_float(NAN);
    CHECK(strstr(r, "an") == NULL && strstr(r, "nf") == NULL,
          "null output contains no NaN/Inf residue");
    free(r);

    printf("\n== adjust_status_tests: %d passed, %d failed ==\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
