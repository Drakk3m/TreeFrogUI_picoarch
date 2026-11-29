#ifndef RA_V1_PROGRESS_H
#define RA_V1_PROGRESS_H

#include "ra_v1_limits.h"
#include "ra_v1_slots.h"
#include <stdbool.h>
#include <stdint.h>

struct ra_v1_progress {
    int directory;
    const char *scope;
    const char *const *ids;
    unsigned count;
    bool unlocked[RA_V1_ACHIEVEMENTS];
    bool uncertain;
    uint32_t generation;
};

/* Create only a new scope. Caller owns the sole writer lease and supplies
 * canonical scope bytes and ASCII-sorted achievement IDs from validation. */
enum ra_v1_write_result ra_v1_progress_create(struct ra_v1_progress *state, int directory,
    const char *canonical_scope, const char *const *ids, unsigned count);
enum ra_v1_write_result ra_v1_progress_unlock(struct ra_v1_progress *state, const char *id);

#endif
