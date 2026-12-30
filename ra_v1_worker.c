#include "ra_v1_progress.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct ra_v1_worker {
    pthread_t thread;
    pthread_mutex_t mutex;
    pthread_cond_t ready;
    struct ra_v1_progress *progress;
    enum ra_v1_event_state status[RA_V1_ACHIEVEMENTS];
    bool queued[RA_V1_ACHIEVEMENTS];
    bool stopping;
    unsigned queued_count, peak;
};

static unsigned lookup(const struct ra_v1_worker *worker, const char *id)
{
    unsigned i = 0;
    while (i < worker->progress->count && strcmp(worker->progress->ids[i], id)) ++i;
    return i;
}

static void *persist(void *data)
{
    struct ra_v1_worker *worker = data;
    pthread_mutex_lock(&worker->mutex);
    for (;;) {
        unsigned i = 0;
        while (i < worker->progress->count && !worker->queued[i]) ++i;
        if (i == worker->progress->count) {
            if (worker->stopping) break;
            pthread_cond_wait(&worker->ready, &worker->mutex);
            continue;
        }
        worker->queued[i] = false;
        --worker->queued_count;
        pthread_mutex_unlock(&worker->mutex);
        const char *id = worker->progress->ids[i];
        struct timespec start = {0}, stop = {0};
        clock_gettime(CLOCK_MONOTONIC, &start);
        enum ra_v1_write_result result = ra_v1_progress_unlock(worker->progress, id);
        clock_gettime(CLOCK_MONOTONIC, &stop);
        double ms = (stop.tv_sec - start.tv_sec) * 1000.0 +
                    (stop.tv_nsec - start.tv_nsec) / 1000000.0;
        enum ra_v1_event_state status = result == RA_V1_WRITE_DURABLE ? RA_V1_EVENT_DURABLE :
            result == RA_V1_WRITE_UNCERTAIN ? RA_V1_EVENT_UNCERTAIN : RA_V1_EVENT_UNSAVED;
        fprintf(stderr, "RA-V1: persistence %s %s in %.3f ms\n", id,
            status == RA_V1_EVENT_DURABLE ? "durable" :
            status == RA_V1_EVENT_UNCERTAIN ? "uncertain" : "unsaved", ms);
        pthread_mutex_lock(&worker->mutex);
        worker->status[i] = status;
    }
    pthread_mutex_unlock(&worker->mutex);
    return NULL;
}

struct ra_v1_worker *ra_v1_worker_start(struct ra_v1_progress *state)
{
    struct ra_v1_worker *worker = calloc(1, sizeof *worker);
    if (!worker) return NULL;
    worker->progress = state;
    for (unsigned i = 0; i < state->count; ++i)
        worker->status[i] = state->records[i].present ? RA_V1_EVENT_DURABLE : RA_V1_EVENT_UNSAVED;
    if (pthread_mutex_init(&worker->mutex, NULL)) goto fail;
    if (pthread_cond_init(&worker->ready, NULL)) goto destroy_mutex;
    pthread_attr_t attr;
    if (pthread_attr_init(&attr)) goto destroy_cond;
    int result = pthread_attr_setstacksize(&attr, RA_V1_WORKER_STACK_BYTES);
    if (!result) result = pthread_create(&worker->thread, &attr, persist, worker);
    pthread_attr_destroy(&attr);
    if (result) goto destroy_cond;
    return worker;
destroy_cond:
    pthread_cond_destroy(&worker->ready);
destroy_mutex:
    pthread_mutex_destroy(&worker->mutex);
fail:
    free(worker);
    return NULL;
}

bool ra_v1_worker_queue(struct ra_v1_worker *worker, const char *id)
{
    if (!worker) return false;
    unsigned i = lookup(worker, id);
    if (i == worker->progress->count) return false;
    pthread_mutex_lock(&worker->mutex);
    if (!worker->stopping && worker->status[i] == RA_V1_EVENT_UNSAVED) {
        worker->status[i] = RA_V1_EVENT_PENDING;
        worker->queued[i] = true;
        if (++worker->queued_count > worker->peak) worker->peak = worker->queued_count;
        pthread_cond_signal(&worker->ready);
    }
    bool durable = worker->status[i] == RA_V1_EVENT_DURABLE;
    pthread_mutex_unlock(&worker->mutex);
    return durable;
}

enum ra_v1_event_state ra_v1_worker_status(void *context, const char *id)
{
    struct ra_v1_worker *worker = context;
    if (!worker) return RA_V1_EVENT_UNSAVED;
    unsigned i = lookup(worker, id);
    if (i == worker->progress->count) return RA_V1_EVENT_UNSAVED;
    pthread_mutex_lock(&worker->mutex);
    enum ra_v1_event_state state = worker->status[i];
    pthread_mutex_unlock(&worker->mutex);
    return state;
}

void ra_v1_worker_stop(struct ra_v1_worker *worker)
{
    if (!worker) return;
    pthread_mutex_lock(&worker->mutex);
    worker->stopping = true;
    pthread_cond_signal(&worker->ready);
    pthread_mutex_unlock(&worker->mutex);
    pthread_join(worker->thread, NULL);
    fprintf(stderr, "RA-V1: drained persistence queue, peak %u, control %zu bytes\n",
            worker->peak, sizeof *worker);
    pthread_cond_destroy(&worker->ready);
    pthread_mutex_destroy(&worker->mutex);
    free(worker);
}
