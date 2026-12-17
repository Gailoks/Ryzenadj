/* SPDX-License-Identifier: GPL-2.0-only */
#include "adjust_status.h"
#include "ryzenadj.h"

#include <math.h>

double settings_value(uint32_t raw, unsigned divisor)
{
	return (double)raw / divisor;
}

static bool matches_readback(uint32_t raw, unsigned divisor, float value)
{
	/* On the tested SMU 30000 mW is stored as 30.0000019f, and
	 * 60000 mW as 60.0000038f: float32 scaling by a rounded 1/1000.
	 * Accept either representation, without a general tolerance. */
	return value == (float)settings_value(raw, divisor) ||
	       (divisor == 1000 && value == (float)raw * 0.001f);
}

static bool proves_match(uint32_t raw, unsigned divisor, float value)
{
	return matches_readback(raw, divisor, value) &&
	       !(raw > 0 && matches_readback(raw - 1, divisor, value)) &&
	       !(raw < UINT32_MAX && matches_readback(raw + 1, divisor, value));
}

enum adjust_status classify_adjust(int rc, uint32_t raw, unsigned divisor,
                                   float readback, float earlier_readback)
{
	switch (rc) {
	case 0: break;
	case ADJ_ERR_FAM_UNSUPPORTED:
	case ADJ_ERR_SMU_UNSUPPORTED: return ADJST_UNSUPPORTED;
	case ADJ_ERR_SMU_REJECTED:
	case ADJ_ERR_SMU_BUSY: return ADJST_REJECTED;
	default: return ADJST_UNKNOWN;
	}
	if (!isfinite(readback))
		return ADJST_ACCEPTED_UNVERIFIED;

	/* Compare at float32 representation precision. A decimal tolerance
	 * would hide distinct requests as close as one input step (e.g. 1 mW). */
	if (matches_readback(raw, divisor, readback))
		return proves_match(raw, divisor, readback) ? ADJST_VERIFIED : ADJST_ACCEPTED_UNVERIFIED;
	if (proves_match(raw, divisor, earlier_readback))
		return ADJST_OVERRIDDEN;
	return ADJST_MISMATCH;
}

const char *adjust_status_str(enum adjust_status status)
{
	switch (status) {
	case ADJST_VERIFIED: return "VERIFIED";
	case ADJST_ACCEPTED_UNVERIFIED: return "ACCEPTED_UNVERIFIED";
	case ADJST_REJECTED: return "REJECTED";
	case ADJST_UNSUPPORTED: return "UNSUPPORTED";
	case ADJST_MISMATCH: return "MISMATCH";
	case ADJST_OVERRIDDEN: return "OVERRIDDEN";
	default: return "UNKNOWN";
	}
}

const char *smu_response_text(int rc)
{
	switch (rc) {
	case 0: return "OK";
	case ADJ_ERR_FAM_UNSUPPORTED: return "FAMILY_UNSUPPORTED";
	case ADJ_ERR_SMU_UNSUPPORTED: return "SMU_UNSUPPORTED";
	case ADJ_ERR_SMU_REJECTED: return "REJECTED";
	case ADJ_ERR_SMU_BUSY: return "BUSY";
	case ADJ_ERR_SMU_TIMEOUT: return "TIMEOUT";
	case ADJ_ERR_MEMORY_ACCESS: return "ACCESS_ERROR";
	default: return "UNKNOWN";
	}
}

int adjust_exit_code(int rc, enum adjust_status status)
{
	switch (rc) {
	case 0: break;
	case ADJ_ERR_FAM_UNSUPPORTED:
	case ADJ_ERR_SMU_UNSUPPORTED: return RYZENADJ_EXIT_UNSUPPORTED;
	case ADJ_ERR_SMU_REJECTED:
	case ADJ_ERR_SMU_BUSY: return RYZENADJ_EXIT_SMU_ERROR;
	case ADJ_ERR_SMU_TIMEOUT: return RYZENADJ_EXIT_TIMEOUT;
	default: return RYZENADJ_EXIT_ACCESS_ERROR;
	}
	switch (status) {
	case ADJST_VERIFIED: return RYZENADJ_EXIT_OK;
	case ADJST_ACCEPTED_UNVERIFIED: return RYZENADJ_EXIT_ACCEPTED;
	default: return RYZENADJ_EXIT_MISMATCH;
	}
}

void json_write_float(FILE *out, float value)
{
	if (isfinite(value))
		fprintf(out, "%.9g", value);
	else
		fputs("null", out);
}
