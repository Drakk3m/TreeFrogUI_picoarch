#ifndef RA_V1_SNAPSHOT_H
#define RA_V1_SNAPSHOT_H

#include <stdbool.h>

struct ra_v1_snapshot {
    int fd;
    char path[40];
    char sha256[65];
};

/* On success path names exactly the sealed bytes represented by sha256.
 * Keep the descriptor alive until the consumer will no longer open path.
 * On failure the caller can proceed with ordinary loading and RA disabled.
 */
bool ra_v1_snapshot_open(const char *source, struct ra_v1_snapshot *snapshot);
void ra_v1_snapshot_close(struct ra_v1_snapshot *snapshot);

#endif
