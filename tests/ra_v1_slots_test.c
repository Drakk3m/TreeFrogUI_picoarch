#define _GNU_SOURCE
#include "ra_v1_slots.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned calls, fail_sync;
static int fail_write;

int __real_fsync(int fd);
ssize_t __real_write(int fd, const void *data, size_t size);

int __wrap_fsync(int fd)
{
    if (++calls == fail_sync) {
        errno = EIO;
        return -1;
    }
    return __real_fsync(fd);
}

ssize_t __wrap_write(int fd, const void *data, size_t size)
{
    if (fail_write) {
        errno = ENOSPC;
        return -1;
    }
    return __real_write(fd, data, size);
}

static void check(int dir, const char *name, const char *expected)
{
    char data[32];
    int fd = openat(dir, name, O_RDONLY);
    assert(fd >= 0);
    ssize_t size = read(fd, data, sizeof data);
    assert(size == (ssize_t)strlen(expected) && memcmp(data, expected, (size_t)size) == 0);
    close(fd);
}

int main(void)
{
    char work[] = "/tmp/ra-slot-test-XXXXXX";
    assert(mkdtemp(work));
    int dir = open(work, O_DIRECTORY | O_RDONLY);
    assert(dir >= 0);
    assert(ra_v1_replace_slot(dir, 'a', "old", 3) == RA_V1_WRITE_DURABLE);
    assert(ra_v1_replace_slot(dir, 'b', "older", 5) == RA_V1_WRITE_DURABLE);
    assert(ra_v1_replace_slot(dir, '/', "bad", 3) == RA_V1_WRITE_FAILED);
    for (fail_sync = 1; fail_sync <= 2; ++fail_sync) {
        calls = 0;
        assert(ra_v1_replace_slot(dir, 'b', "new", 3) == RA_V1_WRITE_FAILED);
        check(dir, "b.json", "older");
    }
    fail_sync = 0;
    fail_write = 1;
    assert(ra_v1_replace_slot(dir, 'b', "new", 3) == RA_V1_WRITE_FAILED);
    check(dir, "b.json", "older");
    fail_write = 0;
    fail_sync = 3;
    calls = 0;
    assert(ra_v1_replace_slot(dir, 'b', "new", 3) == RA_V1_WRITE_UNCERTAIN);
    check(dir, "a.json", "old");
    check(dir, "b.json", "new");
    assert(unlinkat(dir, "a.json", 0) == 0);
    assert(unlinkat(dir, "b.json", 0) == 0);
    close(dir);
    assert(rmdir(work) == 0);
    puts("PASS slot replacement, full storage, file and directory sync failures");
}
