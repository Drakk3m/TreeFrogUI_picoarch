#ifndef RA_V1_NES_H
#define RA_V1_NES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ra_v1_limits.h"

#define RA_V1_NES_RAM_SIZE 2048u
#define RA_V1_NES_TERMS 32u
#define RA_V1_NES_HITS 9999u
#define RA_V1_NES_TRIGGER_BYTES 4096u
#define RA_V1_NES_SET_BUDGET (128u * 1024u)

/* core_sha256 must come from the installed core, never a capability file. */
bool ra_v1_nes_provider(const char *core_sha256, unsigned console_id,
                        size_t system_ram_size);
/* Returns the rcheevos allocation size, or zero for an inadmissible trigger. */
size_t ra_v1_nes_trigger_size(const char *condition, size_t length);

bool ra_v1_nes_read(const uint8_t *ram, size_t size, uint32_t address,
                    uint32_t width, uint32_t *value);

#endif
