#ifndef RA_V1_NES_H
#define RA_V1_NES_H

#include <stdbool.h>
#include <stddef.h>
#include "ra_v1_limits.h"

enum ra_v1_nes_feature {
    RA_V1_BYTE = 1u << 0,
    RA_V1_DELTA = 1u << 1,
    RA_V1_MEASURED = 1u << 2,
    RA_V1_RESET_IF = 1u << 3,
    RA_V1_HITCOUNT = 1u << 4,
    RA_V1_AUTHORIZED_DIRECT = 1u << 8
};

#define RA_V1_NES_RAM_SIZE 2048u
#define RA_V1_NES_TERMS 32u
#define RA_V1_NES_HITS 9999u
#define RA_V1_NES_TRIGGER_BYTES 4096u
#define RA_V1_NES_SET_BUDGET (128u * 1024u)

/* core_sha256 must come from the installed core, never a capability file. */
bool ra_v1_nes_provider(const char *core_sha256, unsigned console_id,
                        size_t system_ram_size);
/* Returns the rcheevos allocation size, or zero for an inadmissible trigger. */
size_t ra_v1_nes_trigger_size(const char *condition, size_t length,
                             unsigned declared_features);

#endif
