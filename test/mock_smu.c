/* SPDX-License-Identifier: GPL-2.0-only */
/* Fake SMN registers and independent PM fixtures for the real CLI and API. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ryzenadj.h"

static struct registers {
	uint32_t msg, rep, arg_base, response, args[6];
	char name;
} mp1 = {0x3B10528, 0x3B10578, 0x3B10998, 1, {0}, 'M'},
  psmu = {0x3B10A20, 0x3B10A80, 0x3B10A88, 1, {0}, 'P'};
static unsigned snapshots;

static unsigned env_number(const char *name, unsigned fallback)
{
	const char *value = getenv(name);
	return value ? strtoul(value, NULL, 0) : fallback;
}

enum ryzen_family cpuid_get_family(void)
{
	if (getenv("MOCK_RENOIR"))
		return FAM_RENOIR;
	return getenv("MOCK_PHOENIX") ? FAM_PHOENIX : FAM_HAWKPOINT;
}

os_access_obj_t *init_os_access_obj(void)
{
	if (getenv("MOCK_INIT_FAIL"))
		return NULL;
	os_access_obj_t *obj = calloc(1, sizeof(*obj));
	if (obj) {
		obj->using_smu_driver = true;
		obj->access.kmod.pm_table_size = env_number("MOCK_SIZE", 2816);
		if (getenv("MOCK_RENOIR"))
			mp1.rep = 0x3B10564;
		if (getenv("MOCK_PRE_TIMEOUT"))
			mp1.response = 0;
	}
	return obj;
}

int init_mem_obj(os_access_obj_t *obj, uintptr_t addr)
{
	(void)obj; (void)addr;
	return -1;
}

bool is_using_smu_driver(const os_access_obj_t *obj)
{
	return obj->using_smu_driver;
}

void free_os_access_obj(os_access_obj_t *obj)
{
	free(obj);
}

static struct registers *register_bank(uint32_t address)
{
	return address >= psmu.msg ? &psmu : &mp1;
}

int smn_reg_read(const os_access_obj_t *obj, uint32_t addr, uint32_t *value)
{
	(void)obj;
	struct registers *reg = register_bank(addr);
	if (addr == reg->rep)
		*value = reg->response;
	else if (addr >= reg->arg_base && addr < reg->arg_base + sizeof(reg->args))
		*value = reg->args[(addr - reg->arg_base) / 4];
	else
		return -1;
	return 0;
}

int smn_reg_write(const os_access_obj_t *obj, uint32_t addr, uint32_t value)
{
	(void)obj;
	struct registers *reg = register_bank(addr);
	if (addr == reg->rep) {
		reg->response = value;
	} else if (addr == reg->msg) {
		fprintf(stderr, "mock %c %02x %u\n", reg->name, value, reg->args[0]);
		if (reg == &mp1 && value == env_number("MOCK_FAIL_ID", UINT32_MAX)) {
			const char *fault = getenv("MOCK_FAULT");
			if (strcmp(fault, "access") == 0)
				return -1;
			reg->response = strtoul(fault, NULL, 0);
			return 0;
		}
		reg->response = REP_MSG_OK;
		if (reg == &psmu && value == 0x06)
			reg->args[0] = env_number("MOCK_VERSION", 0x4c0009);
		if (reg == &mp1 && value == 0x03)
			reg->args[0] = env_number("MOCK_BIOS_VERSION", 18);
	} else if (addr >= reg->arg_base && addr < reg->arg_base + sizeof(reg->args)) {
		reg->args[(addr - reg->arg_base) / 4] = value;
	} else {
		return -1;
	}
	return 0;
}

static void write_float(void *bytes, size_t size, size_t offset, float value)
{
	if (offset + sizeof(value) <= size)
		memcpy((char *)bytes + offset, &value, sizeof(value));
}

int copy_pm_table(const os_access_obj_t *obj, void *buffer, size_t size)
{
	(void)obj;
	if (++snapshots == env_number("MOCK_FAIL_SNAPSHOT", 0))
		return -1;
	const char *power = getenv("MOCK_POWER");
	memset(buffer, 0, size);
	write_float(buffer, size, 0x08, 60.000003814697266f);
	write_float(buffer, size, 0x10, power ? strtof(power, NULL) : 30);
	write_float(buffer, size, 0x40, 85);
	write_float(buffer, size, 0x768, 23);
	write_float(buffer, size, 0x76c, 24);
	write_float(buffer, size, 0x7d8, 30);
	write_float(buffer, size, 0x918, 17);
	write_float(buffer, size, 0x91c, 19);
	write_float(buffer, size, 0x804, INFINITY);
	write_float(buffer, size, 0x8a4, 3.75f);
	return 0;
}
