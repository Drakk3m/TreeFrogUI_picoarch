#ifndef RA_V1_SLOTS_H
#define RA_V1_SLOTS_H

#include <stddef.h>

enum ra_v1_write_result {
    RA_V1_WRITE_FAILED,    /* Slot was left intact. */
    RA_V1_WRITE_DURABLE,
    RA_V1_WRITE_UNCERTAIN  /* Rename succeeded. A later recovery must verify. */
};

/* The caller holds a single-writer lease, chooses the older/invalid slot,
 * and supplies a validated serialized envelope. The directory fd is the
 * already opened and verified scope directory. */
enum ra_v1_write_result ra_v1_replace_slot(int dir, char slot,
                                            const void *json, size_t bytes);

#endif
