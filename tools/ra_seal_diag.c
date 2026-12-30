#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#ifndef F_ADD_SEALS
#define F_ADD_SEALS 1033
#define F_GET_SEALS 1034
#define F_SEAL_SEAL 1
#define F_SEAL_SHRINK 2
#define F_SEAL_GROW 4
#define F_SEAL_WRITE 8
#endif

static int show(const char *operation, int result)
{
    int error = result < 0 ? errno : 0;
    printf("%s result=%d errno=%d (%s)\n", operation, result, error, strerror(error));
    return error;
}

static int exercise(size_t bytes)
{
    struct timespec start, stop;
    clock_gettime(CLOCK_MONOTONIC, &start);
    printf("requested_bytes=%zu\n", bytes);
#ifdef SYS_memfd_create
    int fd = syscall(SYS_memfd_create, "r36sx-ra-diagnostic", 3u);
#else
    errno = ENOSYS;
    int fd = -1;
#endif
    if (show("memfd_create", fd)) return 1;
    char block[4096];
    memset(block, 0xA5, sizeof block);
    int failed = 0;
    for (size_t offset = 0; offset < bytes && !failed;) {
        size_t count = bytes - offset;
        if (count > sizeof block) count = sizeof block;
        ssize_t written = write(fd, block, count);
        if (written <= 0) failed = show("write sample", (int)written) || written == 0;
        else offset += (size_t)written;
    }
    int required = F_SEAL_WRITE | F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL;
    failed |= show("F_ADD_SEALS", fcntl(fd, F_ADD_SEALS, required)) != 0;
    int applied = fcntl(fd, F_GET_SEALS);
    failed |= show("F_GET_SEALS", applied) != 0 || applied != required;
    char path[40];
    snprintf(path, sizeof path, "/proc/self/fd/%d", fd);
    int reader = open(path, O_RDONLY);
    failed |= show("open /proc/self/fd", reader) != 0;
    if (reader >= 0) {
        unsigned char byte = 0;
        failed |= read(reader, &byte, 1) != 1 || byte != 0xA5;
        close(reader);
    }
    failed |= show("pwrite sealed", (int)pwrite(fd, block, 1, 0)) != EPERM;
    failed |= show("shrink sealed", ftruncate(fd, (off_t)bytes - 1)) != EPERM;
    failed |= show("grow sealed", ftruncate(fd, (off_t)bytes + 1)) != EPERM;
    close(fd);
    clock_gettime(CLOCK_MONOTONIC, &stop);
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) == 0)
        printf("process_maxrss_kib=%ld\n", usage.ru_maxrss);
    printf("elapsed_ms=%.3f result=%s\n",
        (stop.tv_sec - start.tv_sec) * 1000.0 + (stop.tv_nsec - start.tv_nsec) / 1000000.0,
        failed ? "FAIL" : "PASS");
    return failed;
}

int main(void)
{
    struct utsname system;
    if (uname(&system) == 0) printf("kernel=%s machine=%s\n", system.release, system.machine);
    int small = exercise(24592);
    int large = exercise(1024 * 1024);
    return small || large;
}
