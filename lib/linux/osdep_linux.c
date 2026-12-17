// SPDX-License-Identifier: LGPL
/* Copyright (C) 2018-2019 Jiaxun Yang <jiaxun.yang@flygoat.com> */
#include <sys/stat.h>

#include "osdep_linux_mem.h"
#include "osdep_linux_smu_kernel_module.h"

static bool is_ryzen_smu_driver_compatible() {
	FILE *drv_ver = fopen("/sys/kernel/ryzen_smu_drv/drv_version", "r");
	int major, minor, patch, ret;

	if (drv_ver == NULL) {
		DBG("failed to open drv_version");
		return false;
	}

	ret = fscanf(drv_ver, "%d.%d.%d", &major, &minor, &patch);
	if (ret == EOF || ret < 3) {
		DBG("failed to parse ryzen_smu version string\n");
		fclose(drv_ver);
		return false;
	}

	if (major != 0 || minor != 1 || patch < 7) {
		fclose(drv_ver);
		return false;
	}

	fclose(drv_ver);
	return true;
}

os_access_obj_t *init_os_access_obj() {
	struct stat stats;

	if (lstat("/sys/kernel/ryzen_smu_drv", &stats) == 0 && is_ryzen_smu_driver_compatible()) {
		fprintf(stderr, "detected compatible ryzen_smu kernel module\n");
		return init_os_access_obj_kmod();
	}

	fprintf(stderr, "no compatible ryzen_smu kernel module found, fallback to /dev/mem\n");
	return init_os_access_obj_mem();
}

int init_mem_obj(os_access_obj_t *os_access, const uintptr_t physAddr) {
	return init_mem_obj_mem(os_access, physAddr);
}

void free_os_access_obj(os_access_obj_t *obj) {
	if (!obj)
		return;
	if (obj->using_smu_driver)
		free_os_access_obj_kmod(obj);
	else
		free_os_access_obj_mem(obj);

}

int smn_reg_read(const os_access_obj_t *obj, uint32_t addr, uint32_t *data) {
	if (obj->using_smu_driver)
		return smn_reg_read_kmod(obj, addr, data);

	return smn_reg_read_mem(obj, addr, data);
}

int smn_reg_write(const os_access_obj_t *obj, uint32_t addr, uint32_t data) {
	if (obj->using_smu_driver)
		return smn_reg_write_kmod(obj, addr, data);
	return smn_reg_write_mem(obj, addr, data);
}

int copy_pm_table(const os_access_obj_t *obj, void *buffer, const size_t size) {
	if (obj->using_smu_driver)
		return copy_pm_table_kmod(obj, buffer, size);

	return copy_pm_table_mem(obj, buffer, size);
}

bool is_using_smu_driver(const os_access_obj_t *obj) {
	return obj->using_smu_driver;
}
