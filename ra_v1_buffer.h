#ifndef RA_V1_BUFFER_H
#define RA_V1_BUFFER_H
#include <stdbool.h>
#include <stddef.h>

struct ra_v1_buffer {
    const void *data;
    size_t size;
    char sha256[65];
};

/* Hash the exact protected span. The caller validates its hash against the
 * package before handing data to a core approved for Libretro buffer loading. */
bool ra_v1_buffer_open(const char *source, struct ra_v1_buffer *buffer);
bool ra_v1_buffer_copy(const void *source, size_t size, struct ra_v1_buffer *buffer);
void ra_v1_buffer_close(struct ra_v1_buffer *buffer);
#endif
