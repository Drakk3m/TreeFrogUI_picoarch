#include "ra_v1_nes.h"

#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "rc_internal.h"
#include "rc_validate.h"

bool ra_v1_nes_provider(const char *core_sha256, unsigned console_id,
                        size_t system_ram_size)
{
    static const char approved_core[] =
        "c318c4217bf8c0396161e9a896289d85aa92219e5ef6abf44e89161c2e4954d8";
    return core_sha256 && console_id == 7 &&
           system_ram_size == RA_V1_NES_RAM_SIZE &&
           strcmp(core_sha256, approved_core) == 0;
}


size_t ra_v1_nes_trigger_size(const char *condition, size_t length)
{
    if (!condition || !length || length > RA_V1_CONDITION_BYTES ||
        strnlen(condition, length + 1) != length)
        return 0;
    for (size_t i = 0; i < length; ++i)
        if ((unsigned char)condition[i] < 32 || (unsigned char)condition[i] > 126)
            return 0;

    /* The public size function accepts a prefix for embedded triggers.
     * Standalone package conditions must be consumed in full. */
    const char *end = condition;
    rc_preparse_state_t preparse;
    rc_init_preparse_state(&preparse);
    rc_trigger_with_memrefs_t *parsed = RC_ALLOC(rc_trigger_with_memrefs_t, &preparse.parse);
    rc_parse_trigger_internal(&parsed->trigger, &end, &preparse.parse);
    rc_preparse_alloc_memrefs(NULL, &preparse);
    int bytes = preparse.parse.offset;
    rc_destroy_preparse_state(&preparse);
    if (*end) return 0;
    if (bytes <= 0 || (size_t)bytes > RA_V1_NES_TRIGGER_BYTES) return 0;
    void *buffer = malloc((size_t)bytes);
    if (!buffer) return 0;
    rc_trigger_t *trigger = rc_parse_trigger(buffer, condition, NULL, 0);
    char diagnostic[256];
    bool valid = trigger && rc_validate_trigger_for_console(trigger, diagnostic,
        sizeof diagnostic, 7);
    if (valid) {
        unsigned terms = 0;
        const rc_condset_t *group = trigger->requirement;
        do {
            for (const rc_condition_t *term = group ? group->conditions : NULL;
                 term; term = term->next) {
                if (++terms > RA_V1_NES_TERMS || term->required_hits > RA_V1_NES_HITS)
                    valid = false;
            }
            group = group == trigger->requirement ? trigger->alternative : group->next;
        } while (group && valid);
    }
    free(buffer);
    return valid ? (size_t)bytes : 0;
}

bool ra_v1_nes_read(const uint8_t *ram, size_t size, uint32_t address,
                    uint32_t width, uint32_t *value)
{
    if (!ram || size != RA_V1_NES_RAM_SIZE || !width || width > 4 ||
        address >= size || width > size - address)
        return false;
    *value = 0;
    for (uint32_t i = 0; i < width; ++i)
        *value |= (uint32_t)ram[address + i] << (8 * i);
    return true;
}
