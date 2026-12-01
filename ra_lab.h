#ifndef PICOARCH_RA_LAB_H
#define PICOARCH_RA_LAB_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void ra_lab_open(const char *core, const void *data, size_t bytes, const char *loaded_path);
void ra_lab_close(void);
void ra_lab_discontinuity(void);
void ra_lab_tick(const void *ram, size_t bytes);
bool ra_lab_active(void);
bool ra_lab_notification(void);
void ra_lab_draw(uint16_t *pixels, int width, int height, const unsigned char *font);
void ra_lab_mix(int16_t *left, int16_t *right, unsigned rate);
#endif
