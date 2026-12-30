#ifndef PICOARCH_RA_LAB_H
#define PICOARCH_RA_LAB_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ra_v1_progress.h"

/* Caller owns the verified package through ra_lab_close(). The event
 * callback queues an unlock and returns true only if already durable. */
struct ra_v1_trigger {
    const char *id;
    const char *condition;
    const char *title;
    bool durable;
    const uint16_t *badge_rgb565;
};
typedef bool (*ra_v1_read_callback)(void *, uint32_t, uint32_t, uint32_t *);
typedef bool (*ra_v1_unlock_callback)(void *context, const char *id);
bool ra_lab_open_v1(const char *verified_core_digest, size_t ram_size,
                    const struct ra_v1_trigger *ordered, size_t count,
                    ra_v1_unlock_callback save, void *context);

bool ra_lab_open_mapped(const struct ra_v1_trigger *ordered, size_t count,
                        ra_v1_unlock_callback save, void *context);
void ra_lab_tick_mapped(ra_v1_read_callback read, void *context);

void ra_lab_set_status(enum ra_v1_event_state (*status)(void *, const char *), void *context);

void ra_lab_open(const char *core, const void *data, size_t bytes, const char *loaded_path);
void ra_lab_close(void);
void ra_lab_discontinuity(void);
void ra_lab_tick(const void *ram, size_t bytes);
bool ra_lab_active(void);
bool ra_lab_notification(void);
void ra_lab_draw(uint16_t *pixels, int width, int height, const unsigned char *font);
void ra_lab_mix(int16_t *left, int16_t *right, unsigned rate);
#endif
