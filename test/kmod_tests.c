/* SPDX-License-Identifier: GPL-2.0-only */
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "linux/osdep_linux_smu_kernel_module.h"

enum { SMN = 61, SIZE, TABLE };
static const float sample[] = {12, 20};
static uint64_t size_value = sizeof(sample);
static int size_count = sizeof(size_t), table_count = sizeof(sample);
static int seek_error, read_error, seek_interrupt, read_interrupt, read_calls;
static bool fail_alloc, busy_lock;
static unsigned passed, failed;

#define CHECK(expr) do { \
	if (expr) ++passed; \
	else { ++failed; fprintf(stderr, "line %d: %s\n", __LINE__, #expr); } \
} while (0)

int __wrap_open(const char *path, int flags, ...)
{
	(void)flags;
	if (strstr(path, "/pm_table_size"))
		return SIZE;
	if (strstr(path, "/pm_table"))
		return TABLE;
	return SMN;
}

int __wrap_close(int fd) { (void)fd; return 0; }

int __wrap_flock(int fd, int op)
{
	(void)fd; (void)op;
	if (busy_lock) {
		errno = EWOULDBLOCK;
		return -1;
	}
	return 0;
}

off_t __wrap_lseek(int fd, off_t off, int whence)
{
	if (off || whence != SEEK_SET)
		abort();
	if (fd == TABLE && seek_interrupt) {
		seek_interrupt--;
		errno = EINTR;
		return -1;
	}
	if (fd == TABLE && seek_error) {
		errno = ESPIPE;
		return -1;
	}
	return 0;
}

ssize_t __wrap_read(int fd, void *buffer, size_t count)
{
	if (fd == TABLE) {
		++read_calls;
		if (read_interrupt) {
			read_interrupt--;
			errno = EINTR;
			return -1;
		}
		if (read_error) {
			errno = EIO;
			return -1;
		}
		memset(buffer, 0, count);
		memcpy(buffer, sample, table_count < sizeof(sample) ? table_count : sizeof(sample));
		return table_count;
	}
	if (fd != SIZE || size_count > count)
		abort();
	memcpy(buffer, &size_value, size_count);
	return size_count;
}

void *__real_malloc(size_t size);
void *__wrap_malloc(size_t size)
{
	return fail_alloc ? NULL : __real_malloc(size);
}

static void check_size(int bytes, uint64_t value, size_t expected)
{
	size_count = bytes;
	size_value = value;
	os_access_obj_t *obj = init_os_access_obj_kmod();
	CHECK(obj && obj->access.kmod.pm_table_size == expected);
	if (obj)
		free_os_access_obj_kmod(obj);
}

int main(void)
{
	os_access_obj_t *obj = init_os_access_obj_kmod();
	if (!obj)
		return 1;
	float previous[] = {40, 60};
	CHECK(copy_pm_table_kmod(obj, previous, sizeof(previous)) == 0 &&
	      previous[0] == 12 && previous[1] == 20);
	previous[0] = 40;
	previous[1] = 60;
	for (int i = 0; i < 3; ++i) {
		const int lengths[] = {0, 4, 9};
		table_count = lengths[i];
		read_calls = 0;
		CHECK(copy_pm_table_kmod(obj, previous, sizeof(previous)) < 0);
		CHECK(previous[0] == 40 && previous[1] == 60 && read_calls == 1);
	}
	table_count = sizeof(sample);
	read_error = 1;
	CHECK(copy_pm_table_kmod(obj, previous, sizeof(previous)) < 0 && previous[0] == 40);
	read_error = 0;
	seek_error = 1;
	read_calls = 0;
	CHECK(copy_pm_table_kmod(obj, previous, sizeof(previous)) < 0 && read_calls == 0);
	seek_error = 0;
	fail_alloc = true;
	CHECK(copy_pm_table_kmod(obj, previous, sizeof(previous)) < 0 && read_calls == 0);
	fail_alloc = false;
	CHECK(copy_pm_table_kmod(obj, previous, sizeof(float)) < 0 && read_calls == 0);
	seek_interrupt = read_interrupt = 1;
	CHECK(copy_pm_table_kmod(obj, previous, sizeof(previous)) == 0 &&
	      read_calls == 2 && previous[0] == 12 && previous[1] == 20);
	free_os_access_obj_kmod(obj);

	check_size(sizeof(size_t) / 2, 8, 0);
	check_size(0, 8, 0);
	check_size(3, 8, 0);
	check_size(sizeof(size_t), 0, 0);
	check_size(sizeof(size_t), 6, 0);
	check_size(sizeof(size_t), UINT64_MAX, 0);
	busy_lock = true;
	CHECK(init_os_access_obj_kmod() == NULL);
	printf("kmod: %u passed, %u failed\n", passed, failed);
	return failed != 0;
}
