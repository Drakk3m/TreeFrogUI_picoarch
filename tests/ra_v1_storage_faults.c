/* Link only into the headless test. Affect the progress directory only. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int __real_fsync(int fd);
ssize_t __real_write(int fd, const void *data, size_t count);

static int progress_fd(int fd)
{
    char path[64], target[1024];
    snprintf(path, sizeof path, "/proc/self/fd/%d", fd);
    ssize_t n = readlink(path, target, sizeof target - 1);
    if (n <= 0 || n >= (ssize_t)sizeof target) return 0;
    target[n] = 0;
    return strstr(target, "/progress/v1/") != NULL;
}

int __wrap_fsync(int fd)
{
    static unsigned calls;
    const char *fault = getenv("RA_TEST_STORAGE");
    if (fault && progress_fd(fd)) {
        ++calls;
        if ((!strcmp(fault, "early-sync") && calls == 1) ||
            (!strcmp(fault, "final-sync") && calls == 3)) {
            errno = EIO;
            return -1;
        }
    }
    return __real_fsync(fd);
}

ssize_t __wrap_write(int fd, const void *data, size_t count)
{
    const char *fault = getenv("RA_TEST_STORAGE");
    if (fault && progress_fd(fd) && (!strcmp(fault, "full") || !strcmp(fault, "read-only"))) {
        errno = !strcmp(fault, "full") ? ENOSPC : EROFS;
        return -1;
    }
    return __real_write(fd, data, count);
}
