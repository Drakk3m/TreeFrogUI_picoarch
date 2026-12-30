#ifndef RA_V1_NES_H
#define RA_V1_NES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ra_v1_limits.h"

#define RA_V1_NES_RAM_SIZE 2048u
/* Native standalone size sum. The separate wire cap bounds parser input. */
#define RA_V1_NES_SET_BUDGET (128u * 1024u)

/* core_sha256 must come from the installed core, never a capability file. */
bool ra_v1_nes_provider(const char *core_sha256, unsigned console_id,
                        size_t system_ram_size);
enum ra_v1_trigger_error {
    RA_V1_TRIGGER_DOCUMENT = -1,
    RA_V1_TRIGGER_PARSE = -2,
    RA_V1_TRIGGER_BUDGET = -3
};
/* Positive values are native standalone trigger bytes, including memrefs. */
int ra_v1_nes_trigger_size(const char *condition, size_t length, size_t bytes_remaining);

bool ra_v1_nes_read(const uint8_t *ram, size_t size, uint32_t address,
                    uint32_t width, uint32_t *value);

#endif
