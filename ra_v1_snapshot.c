#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "ra_v1_snapshot.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <openssl/evp.h>

/* Linux UAPI values absent from the SDK libc fcntl.h. */
#if defined(SYS_memfd_create) && !defined(F_ADD_SEALS)
#define F_ADD_SEALS 1033
#define F_SEAL_SEAL 0x0001
#define F_SEAL_SHRINK 0x0002
#define F_SEAL_GROW 0x0004
#define F_SEAL_WRITE 0x0008
#endif

#define CONTENT_LIMIT (256u * 1024u * 1024u)

#if defined(SYS_memfd_create)
static bool copy_bytes(int input, int output)
{
    unsigned char bytes[16384];
    size_t total = 0;
    for (;;) {
        ssize_t count = read(input, bytes, sizeof bytes);
        if (count == 0) return total != 0;
        if (count < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if ((size_t)count > CONTENT_LIMIT - total) return false;
        total += (size_t)count;
        size_t offset = 0;
        while (offset < (size_t)count) {
            ssize_t count_written = write(output, bytes + offset, (size_t)count - offset);
            if (count_written < 0 && errno == EINTR) continue;
            if (count_written <= 0) return false;
            offset += (size_t)count_written;
        }
    }
}

static bool digest_bytes(int fd, char hex[65])
{
    static const char digits[] = "0123456789abcdef";
    unsigned char buffer[16384];
    unsigned char digest[32];
    unsigned length = 0;
    EVP_MD_CTX *context = EVP_MD_CTX_new();
    if (!context) return false;
    bool ok = EVP_DigestInit_ex(context, EVP_sha256(), NULL) == 1;
    while (ok) {
        ssize_t count = read(fd, buffer, sizeof buffer);
        if (count < 0 && errno == EINTR) continue;
        if (count == 0) break;
        ok = count > 0 && EVP_DigestUpdate(context, buffer, (size_t)count) == 1;
    }
    ok = ok && EVP_DigestFinal_ex(context, digest, &length) == 1 && length == sizeof digest;
    EVP_MD_CTX_free(context);
    if (!ok) return false;
    for (unsigned i = 0; i < sizeof digest; ++i) {
        hex[2 * i] = digits[digest[i] >> 4];
        hex[2 * i + 1] = digits[digest[i] & 15];
    }
    hex[64] = '\0';
    return true;
}
#endif

bool ra_v1_snapshot_open(const char *source, struct ra_v1_snapshot *snapshot)
{
    *snapshot = (struct ra_v1_snapshot){.fd = -1};
#if defined(SYS_memfd_create)
    /* MFD_CLOEXEC | MFD_ALLOW_SEALING, also on SDKs predating memfd_create(). */
    const unsigned memfd_flags = 3;
    int input = open(source, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (input < 0) return false;
    struct stat before;
    bool regular = fstat(input, &before) == 0 && S_ISREG(before.st_mode) &&
                   before.st_size > 0 && (uintmax_t)before.st_size <= CONTENT_LIMIT;
    int memory = regular ? (int)syscall(SYS_memfd_create, "r36sx-ra", memfd_flags) : -1;
    bool copied = memory >= 0 && copy_bytes(input, memory);
    close(input);
    if (memory < 0) return false;

    bool sealed = copied &&
        fcntl(memory, F_ADD_SEALS, F_SEAL_WRITE | F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL) == 0;
    if (sealed) {
        int count = snprintf(snapshot->path, sizeof snapshot->path, "/proc/self/fd/%d", memory);
        int verified = count > 0 && (size_t)count < sizeof snapshot->path
                       ? open(snapshot->path, O_RDONLY | O_CLOEXEC) : -1;
        if (verified >= 0) {
            struct stat expected, actual;
            bool same = fstat(memory, &expected) == 0 && fstat(verified, &actual) == 0 &&
                        expected.st_dev == actual.st_dev && expected.st_ino == actual.st_ino;
            bool hashed = same && digest_bytes(verified, snapshot->sha256);
            close(verified);
            if (hashed) {
                snapshot->fd = memory;
                return true;
            }
        }
    }
    close(memory);
    snapshot->path[0] = '\0';
#else
    (void)source;
#endif
    return false;
}

void ra_v1_snapshot_close(struct ra_v1_snapshot *snapshot)
{
    if (snapshot->fd >= 0) close(snapshot->fd);
    *snapshot = (struct ra_v1_snapshot){.fd = -1};
}
