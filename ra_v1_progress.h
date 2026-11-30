#ifndef RA_V1_PROGRESS_H
#define RA_V1_PROGRESS_H

#include "ra_v1_limits.h"
#include "ra_v1_slots.h"
#include <stdbool.h>
#include <stdint.h>

struct ra_v1_record {
    bool present;
    uint32_t time;
    char core[65];
};

struct ra_v1_progress {
    int directory;
    const char *scope;
    const char *const *ids;
    unsigned count;
    struct ra_v1_record records[RA_V1_ACHIEVEMENTS];
    bool uncertain;
    uint32_t generation;
    char next_slot;
};

enum ra_v1_event_state {
    RA_V1_EVENT_PENDING, RA_V1_EVENT_DURABLE, RA_V1_EVENT_UNSAVED, RA_V1_EVENT_UNCERTAIN
};

void ra_v1_progress_digest(const char *data, size_t size, char hex[65]);
bool ra_v1_progress_event_id(const char *scope, const char *id, char hex[65]);
enum ra_v1_write_result ra_v1_progress_create(struct ra_v1_progress *state, int directory,
    const char *canonical_scope, const char *const *ids, unsigned count);
enum ra_v1_write_result ra_v1_progress_unlock(struct ra_v1_progress *state, const char *id);

struct ra_v1_worker;
struct ra_v1_worker *ra_v1_worker_start(struct ra_v1_progress *state);
bool ra_v1_worker_queue(struct ra_v1_worker *worker, const char *id);
enum ra_v1_event_state ra_v1_worker_status(void *worker, const char *id);
void ra_v1_worker_stop(struct ra_v1_worker *worker);

#endif
