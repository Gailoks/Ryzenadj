// SPDX-License-Identifier: LGPL
/* Copyright (C) 2018-2019 Jiaxun Yang <jiaxun.yang@flygoat.com> */
/* Ryzen NB SMU Service Request Operations */
#include <stdlib.h>
#include <time.h>

#include "ryzenadj.h"

#define SMU_TEST_MSG 0x1
#define MAILBOX_TIMEOUT_MS 250

/* MP1 and PSMU use different mailboxes. */
struct mailbox {
	uint32_t msg, rep, args;
};

static struct mailbox mp1_mailbox(enum ryzen_family family)
{
	switch (family) {
	case FAM_REMBRANDT:
	case FAM_VANGOGH:
	case FAM_MENDOCINO:
	case FAM_PHOENIX:
	case FAM_HAWKPOINT:
		return (struct mailbox){0x3B10528, 0x3B10578, 0x3B10998};
	case FAM_KRACKANPOINT:
	case FAM_STRIXPOINT:
	case FAM_STRIXHALO:
		return (struct mailbox){0x3B10928, 0x3B10978, 0x3B10998};
	case FAM_DRAGONRANGE:
	case FAM_FIRERANGE:
		return (struct mailbox){0x3B10530, 0x3B1057C, 0x3B109C4};
	default:
		return (struct mailbox){0x3B10528, 0x3B10564, 0x3B10998};
	}
}

static struct mailbox psmu_mailbox(enum ryzen_family family)
{
	if (family == FAM_DRAGONRANGE || family == FAM_FIRERANGE)
		return (struct mailbox){0x3B10524, 0x3B10570, 0x3B10A40};
	return (struct mailbox){0x3B10A20, 0x3B10A80, 0x3B10A88};
}

static int64_t monotonic_ms(void)
{
#ifdef _WIN32
	return GetTickCount64();
#else
	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
		return -1;
	return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

/* Transport status is separate from the response register's value. */
static uint32_t wait_for_response(smu_t smu, uint32_t *response)
{
	int64_t start = monotonic_ms();
	if (start < 0)
		return REP_TRANSPORT_ACCESS;
	for (;;) {
		int64_t now = monotonic_ms();
		if (now < 0)
			return REP_TRANSPORT_ACCESS;
		if (now - start >= MAILBOX_TIMEOUT_MS)
			return REP_TRANSPORT_TIMEOUT;
		if (smn_reg_read(smu->os_access, smu->rep, response) < 0)
			return REP_TRANSPORT_ACCESS;
		if (*response)
			return REP_MSG_OK;
#ifdef _WIN32
		Sleep(1);
#else
		const struct timespec pause = {0, 1000000};
		nanosleep(&pause, NULL);
#endif
	}
}

static uint32_t request(smu_t smu, uint32_t id, smu_service_args_t *args,
                        bool probe, bool read_args)
{
	uint32_t response;
	uint32_t words[] = {args->arg0, args->arg1, args->arg2, args->arg3, args->arg4, args->arg5};
	/* Do not clobber a mailbox that still has a request in flight. */
	uint32_t status = wait_for_response(smu, &response);
	if (status != REP_MSG_OK)
		return status;
	for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
		if (smn_reg_write(smu->os_access, smu->arg_base + 4 * i, words[i]) < 0)
			return REP_TRANSPORT_ACCESS;
	}
	if (probe && (smn_reg_read(smu->os_access, smu->arg_base, &response) < 0 ||
	              response != words[0]))
		return REP_TRANSPORT_ACCESS;

	DBG("SMU request 0x%x arg0=0x%x\n", id, args->arg0);
	if (smn_reg_write(smu->os_access, smu->rep, 0) < 0 ||
	    smn_reg_write(smu->os_access, smu->msg, id) < 0)
		return REP_TRANSPORT_ACCESS;
	status = wait_for_response(smu, &response);
	if (status != REP_MSG_OK)
		return status;
	DBG("SMU response to 0x%x: 0x%x\n", id, response);
	if (response != REP_MSG_OK || !read_args)
		return response;

	for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
		if (smn_reg_read(smu->os_access, smu->arg_base + 4 * i, &words[i]) < 0)
			return REP_TRANSPORT_ACCESS;
	}
	*args = (smu_service_args_t){words[0], words[1], words[2], words[3], words[4], words[5]};
	return REP_MSG_OK;
}

uint32_t smu_service_req(smu_t smu, uint32_t id, smu_service_args_t *args)
{
	return request(smu, id, args, false, true);
}

uint32_t smu_service_set(smu_t smu, uint32_t id, uint32_t value)
{
	smu_service_args_t args = {value, 0, 0, 0, 0, 0};
	return request(smu, id, &args, false, false);
}

smu_t get_smu(os_access_obj_t *obj, int smu_type, enum ryzen_family family, uint32_t *response)
{
	*response = REP_TRANSPORT_ACCESS;
	if (smu_type != TYPE_MP1 && smu_type != TYPE_PSMU)
		return NULL;
	smu_t smu = malloc(sizeof(*smu));
	if (!smu)
		return NULL;

	struct mailbox mb = smu_type == TYPE_MP1 ? mp1_mailbox(family) : psmu_mailbox(family);
	*smu = (struct _smu_t){obj, mb.msg, mb.rep, mb.args};

	smu_service_args_t test = {0x47, 0, 0, 0, 0, 0};
	*response = request(smu, SMU_TEST_MSG, &test, true, false);
	if (*response == REP_MSG_OK)
		return smu;
	free(smu);
	return NULL;
}
