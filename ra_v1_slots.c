#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "ra_v1_slots.h"
#include "ra_v1_limits.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

enum ra_v1_write_result ra_v1_replace_slot(int dir, char slot,
                                            const void *json, size_t bytes)
{
    if ((slot != 'a' && slot != 'b') || !json || !bytes || bytes > RA_V1_DOCUMENT_BYTES)
        return RA_V1_WRITE_FAILED;
    if (fsync(dir) != 0) return RA_V1_WRITE_FAILED;

    char target[] = "a.json";
    target[0] = slot;
    char name[64];
    int fd = -1;
    for (unsigned attempt = 0; attempt < 64; ++attempt) {
        int length = snprintf(name, sizeof name, ".write-%ld-%u", (long)getpid(), attempt);
        if (length <= 0 || (size_t)length >= sizeof name) return RA_V1_WRITE_FAILED;
        fd = openat(dir, name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (fd >= 0 || errno != EEXIST) break;
    }
    if (fd < 0) return RA_V1_WRITE_FAILED;
    const unsigned char *next = json;
    size_t remaining = bytes;
    while (remaining) {
        ssize_t count = write(fd, next, remaining);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        next += count;
        remaining -= (size_t)count;
    }
    int synced = remaining ? -1 : fsync(fd);
    int closed = close(fd);
    if (synced != 0 || closed != 0 || renameat(dir, name, dir, target) != 0) {
        unlinkat(dir, name, 0);
        return RA_V1_WRITE_FAILED;
    }
    return fsync(dir) == 0 ? RA_V1_WRITE_DURABLE : RA_V1_WRITE_UNCERTAIN;
}
