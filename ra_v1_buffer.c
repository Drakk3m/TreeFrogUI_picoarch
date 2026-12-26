#define _POSIX_C_SOURCE 200809L
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "ra_v1_buffer.h"
#include "ra_v1_limits.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <openssl/sha.h>

static bool seal_buffer(void *memory, size_t size, struct ra_v1_buffer *buffer)
{
    if (mprotect(memory, size, PROT_READ)) return false;
    unsigned char digest[32];
    if (!SHA256(memory, size, digest)) return false;
    const char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < sizeof digest; ++i) {
        buffer->sha256[i * 2] = hex[digest[i] >> 4];
        buffer->sha256[i * 2 + 1] = hex[digest[i] & 15];
    }
    buffer->data = memory;
    buffer->size = size;
    return true;
}

bool ra_v1_buffer_copy(const void *source, size_t size, struct ra_v1_buffer *buffer)
{
    *buffer = (struct ra_v1_buffer){0};
    if (!source || !size || size > RA_V1_CONTENT_BYTES) return false;
    void *memory = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) return false;
    memcpy(memory, source, size);
    if (seal_buffer(memory, size, buffer)) return true;
    munmap(memory, size);
    return false;
}

bool ra_v1_buffer_open(const char *source, struct ra_v1_buffer *buffer)
{
    *buffer = (struct ra_v1_buffer){0};
    int fd = open(source, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    struct stat info;
    void *memory = MAP_FAILED;
    size_t size = 0;
    if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
        (uintmax_t)info.st_size > RA_V1_CONTENT_BYTES) goto fail;
    size = (size_t)info.st_size;
    memory = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) goto fail;
    for (size_t offset = 0; offset < size;) {
        ssize_t got = read(fd, (char *)memory + offset, size - offset);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) goto fail;
        offset += (size_t)got;
    }
    unsigned char extra;
    ssize_t more;
    do { more = read(fd, &extra, 1); } while (more < 0 && errno == EINTR);
    if (more != 0) goto fail;
    if (!seal_buffer(memory, size, buffer)) goto fail;
    close(fd);
    return true;
fail:
    if (memory != MAP_FAILED) munmap(memory, size);
    close(fd);
    return false;
}

void ra_v1_buffer_close(struct ra_v1_buffer *buffer)
{
    if (buffer->data) munmap((void *)buffer->data, buffer->size);
    *buffer = (struct ra_v1_buffer){0};
}
