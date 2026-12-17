// SPDX-License-Identifier: LGPL
/* Backend which uses the sysfs interface provided by the ryzen_smu kernel module. */
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include "osdep_linux_smu_kernel_module.h"

static ssize_t snapshot_read(int fd, void *buffer, size_t size)
{
	ssize_t count;
	off_t offset;
	do {
		offset = lseek(fd, 0, SEEK_SET);
	} while (offset == -1 && errno == EINTR);
	if (offset != 0)
		return -1;
	do {
		count = read(fd, buffer, size);
	} while (count == -1 && errno == EINTR);
	return count;
}

static size_t get_pm_table_size(void)
{
	const int fd = open("/sys/kernel/ryzen_smu_drv/pm_table_size", O_RDONLY | O_CLOEXEC);
	if (fd == -1)
		return 0;

	/* The driver exports a native size_t. Require the matching ABI:
	 * accepting four bytes here on x86-64 would hide a short read. */
	unsigned char raw[sizeof(size_t) + 1];
	ssize_t count = snapshot_read(fd, raw, sizeof(raw));
	close(fd);
	if (count != sizeof(size_t))
		return 0;

	size_t size;
	memcpy(&size, raw, sizeof(size));
	long page_size = sysconf(_SC_PAGESIZE);
	if (page_size <= 0 || size < sizeof(float) || size > (uint64_t)page_size ||
	    size % sizeof(float) != 0)
		return 0;
	return size;
}

os_access_obj_t *init_os_access_obj_kmod(void)
{
	os_access_obj_t *obj = calloc(1, sizeof(*obj));
	if (!obj)
		return NULL;

	int fd = open("/sys/kernel/ryzen_smu_drv/smn", O_RDWR | O_CLOEXEC);
	if (fd == -1 || flock(fd, LOCK_EX | LOCK_NB) < 0) {
		fprintf(stderr, "Unable to obtain ryzen_smu SMN access: %s\n", strerror(errno));
		if (fd != -1)
			close(fd);
		free(obj);
		return NULL;
	}
	/* The driver protects an individual PCI access, not a sysfs mailbox
	 * transaction. Serialize cooperating clients from init through readback. */
	obj->using_smu_driver = true;
	obj->access.kmod.smn_fd = fd;
	/* A broken PM interface must not prevent issuing supported SMU commands. */
	obj->access.kmod.pm_table_size = get_pm_table_size();
	obj->access.kmod.pm_table_fd = open("/sys/kernel/ryzen_smu_drv/pm_table", O_RDONLY | O_CLOEXEC);
	return obj;
}

void free_os_access_obj_kmod(os_access_obj_t *obj)
{
	if (obj->access.kmod.pm_table_fd >= 0)
		close(obj->access.kmod.pm_table_fd);
	close(obj->access.kmod.smn_fd);
	free(obj);
}

static int smn_write(int fd, const void *buffer, size_t size)
{
	/* Never replay a possibly submitted mailbox write. */
	if (lseek(fd, 0, SEEK_SET) != 0 || write(fd, buffer, size) != (ssize_t)size)
		return -1;
	return 0;
}

int smn_reg_read_kmod(const os_access_obj_t *obj, uint32_t addr, uint32_t *data)
{
	int fd = obj->access.kmod.smn_fd;
	if (smn_write(fd, &addr, sizeof(addr)) < 0)
		return -1;
	return snapshot_read(fd, data, sizeof(*data)) == sizeof(*data) ? 0 : -1;
}

int smn_reg_write_kmod(const os_access_obj_t *obj, uint32_t addr, uint32_t data)
{
	const uint32_t write_buffer[] = {addr, data};
	return smn_write(obj->access.kmod.smn_fd, write_buffer, sizeof(write_buffer));
}

int copy_pm_table_kmod(const os_access_obj_t *obj, void *buffer, size_t size)
{
	long page_size = sysconf(_SC_PAGESIZE);
	if (!buffer || size == 0 || size != obj->access.kmod.pm_table_size ||
	    size % sizeof(float) != 0 || page_size <= 0 || size > (size_t)page_size)
		return -1;

	/* One sysfs show() result per snapshot. Do not stitch short reads or
	 * expose any bytes before the entire, correctly sized result arrives. */
	unsigned char *snapshot = malloc(size + 1);
	if (!snapshot)
		return -1;
	ssize_t count = snapshot_read(obj->access.kmod.pm_table_fd, snapshot, size + 1);
	if (count == (ssize_t)size)
		memcpy(buffer, snapshot, size);
	free(snapshot);
	return count == (ssize_t)size ? 0 : -1;
}
