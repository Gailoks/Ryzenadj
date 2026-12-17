/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef RYZENADJ_ADJUST_STATUS_H
#define RYZENADJ_ADJUST_STATUS_H

#include <stdio.h>
#include <stdint.h>

enum adjust_status {
	ADJST_VERIFIED,
	ADJST_ACCEPTED_UNVERIFIED,
	ADJST_REJECTED,
	ADJST_UNSUPPORTED,
	ADJST_MISMATCH,
	ADJST_OVERRIDDEN,
	ADJST_UNKNOWN,
};

enum ryzenadj_exit_code {
	RYZENADJ_EXIT_OK = 0,
	RYZENADJ_EXIT_ACCEPTED = 1,
	RYZENADJ_EXIT_MISMATCH = 2,
	RYZENADJ_EXIT_UNSUPPORTED = 3,
	RYZENADJ_EXIT_SMU_ERROR = 4,
	RYZENADJ_EXIT_ACCESS_ERROR = 5,
	RYZENADJ_EXIT_TIMEOUT = 6,
	RYZENADJ_EXIT_USAGE = 7,
};

double settings_value(uint32_t raw, unsigned divisor);
/* Use NaN for absent readbacks. Earlier readback must be after this write. */
enum adjust_status classify_adjust(int rc, uint32_t raw, unsigned divisor,
                                   float readback, float earlier_readback);
const char *adjust_status_str(enum adjust_status status);
const char *smu_response_text(int rc);
int adjust_exit_code(int rc, enum adjust_status status);
void json_write_float(FILE *out, float value);

#endif
