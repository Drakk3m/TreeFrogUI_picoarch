#include "ra_v1_nes.h"

#include <string.h>
#include "rc_runtime_types.h"

bool ra_v1_nes_provider(const char *core_sha256, unsigned console_id,
                        size_t system_ram_size)
{
    static const char approved_core[] =
        "c318c4217bf8c0396161e9a896289d85aa92219e5ef6abf44e89161c2e4954d8";
    return core_sha256 && console_id == 7 &&
           system_ram_size == RA_V1_NES_RAM_SIZE &&
           strcmp(core_sha256, approved_core) == 0;
}

static bool decimal(const char **cursor, unsigned max_digits, unsigned max_value)
{
    const char *start = *cursor;
    unsigned value = 0;
    unsigned digits = 0;
    while (**cursor >= '0' && **cursor <= '9' && digits < max_digits) {
        value = value * 10 + (unsigned)(**cursor - '0');
        ++*cursor;
        ++digits;
    }
    return *cursor != start && value <= max_value;
}

static bool operand(const char **cursor, bool literal_allowed, unsigned *features)
{
    if (**cursor == 'd') {
        *features |= RA_V1_DELTA;
        ++*cursor;
    } else if (literal_allowed && strncmp(*cursor, "0xH", 3) != 0) {
        return decimal(cursor, 3, 255);
    }

    if (strncmp(*cursor, "0xH", 3) != 0) return false;
    *cursor += 3;
    unsigned address = 0;
    unsigned digits = 0;
    while (digits < 8) {
        const char c = **cursor;
        unsigned nibble;
        if (c >= '0' && c <= '9') nibble = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') nibble = 10 + (unsigned)(c - 'a');
        else if (c >= 'A' && c <= 'F') nibble = 10 + (unsigned)(c - 'A');
        else break;
        address = address * 16 + nibble;
        if (address >= RA_V1_NES_RAM_SIZE) return false;
        ++*cursor;
        ++digits;
    }
    return digits != 0;
}

static bool comparison(const char **cursor)
{
    switch (*(*cursor)++) {
    case '=':
        return true;
    case '<':
    case '>':
        if (**cursor == '=') ++*cursor;
        return true;
    case '!':
        return *(*cursor)++ == '=';
    default:
        return false;
    }
}

size_t ra_v1_nes_trigger_size(const char *condition, size_t length,
                             unsigned declared_features)
{
    const unsigned supported = RA_V1_BYTE | RA_V1_DELTA | RA_V1_MEASURED |
                               RA_V1_RESET_IF | RA_V1_HITCOUNT;
    char text[RA_V1_CONDITION_BYTES + 1];
    if (!condition || !length || length >= sizeof text ||
        (declared_features & ~supported) || memchr(condition, '\0', length))
        return 0;

    memcpy(text, condition, length);
    text[length] = '\0';
    const char *cursor = text;
    unsigned features = RA_V1_BYTE;

    for (unsigned terms = 0; terms < RA_V1_NES_TERMS; ++terms) {
        if (strncmp(cursor, "M:", 2) == 0) {
            features |= RA_V1_MEASURED;
            cursor += 2;
        } else if (strncmp(cursor, "R:", 2) == 0) {
            features |= RA_V1_RESET_IF;
            cursor += 2;
        }
        if (!operand(&cursor, false, &features) || !comparison(&cursor) ||
            !operand(&cursor, true, &features))
            return 0;
        if (*cursor == '.') {
            features |= RA_V1_HITCOUNT;
            ++cursor;
            if (*cursor < '1' || *cursor > '9' ||
                !decimal(&cursor, 4, RA_V1_NES_HITS) || *cursor++ != '.')
                return 0;
        }
        if (features & ~declared_features) return 0;
        if (!*cursor) {
            int size = rc_trigger_size(text);
            return size > 0 && (unsigned)size <= RA_V1_NES_TRIGGER_BYTES ? (size_t)size : 0;
        }
        if (*cursor++ != '_') return 0;
    }
    return 0;
}
