// SPDX-License-Identifier: LGPL
/* Copyright (C) 2018-2019 Jiaxun Yang <jiaxun.yang@flygoat.com> */
/* Access PCI Config Space - libpci */
#include <sys/mman.h>
#include <pci/pci.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>

#include "osdep_linux_mem.h"

os_access_obj_t *init_os_access_obj_mem() {
	os_access_obj_t *obj = malloc(sizeof(os_access_obj_t));

	if (obj == NULL)
		return NULL;

	memset(obj, 0, sizeof(os_access_obj_t));
	obj->access.mem.table_map = MAP_FAILED;

	obj->access.mem.pci_acc = pci_alloc();
	if (!obj->access.mem.pci_acc) {
		fprintf(stderr, "pci_alloc failed\n");
		goto err_exit;
	}

	pci_init(obj->access.mem.pci_acc);

	obj->access.mem.pci_dev = pci_get_dev(obj->access.mem.pci_acc, 0, 0, 0, 0);
	if (!obj->access.mem.pci_dev) {
		fprintf(stderr, "Unable to get pci device\n");
		pci_cleanup(obj->access.mem.pci_acc);
		goto err_exit;
	}

	pci_fill_info(obj->access.mem.pci_dev, PCI_FILL_IDENT | PCI_FILL_BASES | PCI_FILL_CLASS);
	return obj;

err_exit:
	free(obj);
	return NULL;
}

int init_mem_obj_mem(os_access_obj_t *os_access, const uintptr_t physAddr) {
	const int dev_mem_fd = open("/dev/mem", O_RDONLY | O_CLOEXEC);

	// It is too complicated to check PAT, CONFIG_NONPROMISC_DEVMEM, CONFIG_STRICT_DEVMEM or other dependencies, just try to open /dev/mem
	if (dev_mem_fd >= 0) {
		os_access->access.mem.table_map = mmap(NULL, 0x1000, PROT_READ, MAP_SHARED,
		                                      dev_mem_fd, (off_t)physAddr);
		close(dev_mem_fd);
	}

	return os_access->access.mem.table_map == MAP_FAILED ? -1 : 0;
}

void free_os_access_obj_mem(os_access_obj_t *obj) {
	if (obj == NULL)
		return;

	if (obj->access.mem.pci_dev)
		pci_free_dev(obj->access.mem.pci_dev);

	if (obj->access.mem.pci_acc)
		pci_cleanup(obj->access.mem.pci_acc);

	if (obj->access.mem.table_map != MAP_FAILED)
		munmap(obj->access.mem.table_map, 0x1000);

	free(obj);
}

int smn_reg_read_mem(const os_access_obj_t *obj, uint32_t addr, uint32_t *data) {
	struct pci_dev *device = obj->access.mem.pci_dev;
	uint8_t raw[4];
	if (!pci_write_long(device, NB_PCI_REG_ADDR_ADDR, addr & (~0x3)) ||
	    !pci_read_block(device, NB_PCI_REG_DATA_ADDR, raw, sizeof(raw)))
		return -1;
	*data = (uint32_t)raw[0] | (uint32_t)raw[1] << 8 |
	        (uint32_t)raw[2] << 16 | (uint32_t)raw[3] << 24;
	return 0;
}

int smn_reg_write_mem(const os_access_obj_t *obj, uint32_t addr, uint32_t data) {
	struct pci_dev *device = obj->access.mem.pci_dev;
	return pci_write_long(device, NB_PCI_REG_ADDR_ADDR, addr) &&
	       pci_write_long(device, NB_PCI_REG_DATA_ADDR, data) ? 0 : -1;
}

int copy_pm_table_mem(const os_access_obj_t *obj, void *buffer, const size_t size) {
	if (obj->access.mem.table_map != MAP_FAILED && size <= 0x1000) {
		memcpy(buffer, obj->access.mem.table_map, size);
		return 0;
	}

	DBG("failed to get pm_table from /dev/mem\n");
	return -1;
}
