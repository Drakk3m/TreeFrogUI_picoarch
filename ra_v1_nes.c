#include "ra_v1_nes.h"

#include <string.h>
#include <stdint.h>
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
    if (!**cursor) return false;
    switch (*(*cursor)++) {
    case '=':
        return true;
    case '<':
    case '>':
        if (**cursor == '=') ++*cursor;
        return true;
    case '!':
        if (**cursor != '=') return false;
        ++*cursor;
        return true;
    default:
        return false;
    }
}

/* A conservative native commercial policy. Every memory reference remains
 * a direct static read from the verified 2 KiB provider; no I: pointers,
 * external callbacks or unsupported arithmetic chains. The complete grammar
 * is consumed before native preflight, including alternative groups. */
static bool native_number(const char **cursor, unsigned base, uint32_t max,
                          uint32_t *out)
{
    uint64_t value = 0;
    unsigned digits = 0;
    for (;;) {
        unsigned c = (unsigned char)**cursor;
        unsigned n = c >= '0' && c <= '9' ? c - '0' :
                     c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                     c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99;
        if (n >= base) break;
        if (++digits > (base == 16 ? 8u : 10u)) return false;
        value = value * base + n;
        if (value > max) return false;
        ++*cursor;
    }
    if (!digits) return false;
    *out = (uint32_t)value;
    return true;
}

static bool direct_operand(const char **cursor, bool *reads_memory)
{
    const char *p = *cursor;
    uint32_t value;
    if (*p && strchr("dDpPbB~", *p)) ++p;
    if (*p == '0' && (p[1] == 'x' || p[1] == 'X')) {
        p += 2;
        unsigned width = 2;
        if (*p && strchr("hHlLuUmMnNoOpPqQrRsStTkK", *p)) {
            width = 1;
            ++p;
        } else if (*p && strchr("xXwWgGjJ", *p)) {
            width = 4; /* 24-bit reads are shared as 32-bit by rcheevos. */
            ++p;
        } else if (*p && strchr("iI", *p)) {
            ++p;
        }
        if (!native_number(&p, 16, RA_V1_NES_RAM_SIZE - width, &value)) return false;
        *reads_memory = true;
    } else {
        if (p != *cursor) return false;
        unsigned base = 10;
        if (*p == 'h' || *p == 'H') { base = 16; ++p; }
        if (!native_number(&p, base, UINT32_MAX, &value)) return false;
    }
    *cursor = p;
    return true;
}

static size_t authorized_size(const char *condition, size_t length)
{
    char text[RA_V1_CONDITION_BYTES + 1];
    if (!length || length >= sizeof text || memchr(condition, 0, length)) return 0;
    memcpy(text, condition, length);
    text[length] = 0;
    const char *cursor = text;
    bool reads_memory = false;
    bool alternate = *cursor == 'S' || *cursor == 's';
    if (alternate) ++cursor;
    for (unsigned terms = 0; terms < RA_V1_NES_TERMS; ++terms) {
        bool flagged = *cursor && cursor[1] == ':';
        if (flagged) {
            if (!strchr("PRZNOTMQCDprznotmqcd", *cursor)) return 0;
            cursor += 2;
        }
        if (!direct_operand(&cursor, &reads_memory) ||
            !comparison(&cursor) || !direct_operand(&cursor, &reads_memory)) return 0;
        bool timed = *cursor == '.';
        if (timed) {
            uint32_t hits;
            ++cursor;
            if (!native_number(&cursor, 10, RA_V1_NES_HITS, &hits) ||
                !hits || *cursor++ != '.') return 0;
        }
        if (!*cursor) {
            /* A bounded, standalone constant comparison with explicit hits
             * needs no memory provider reads. Keep all normal runtime gates. */
            if (!reads_memory && (terms || alternate || flagged || !timed)) return 0;
            int bytes = rc_trigger_size(text);
            return bytes > 0 && (unsigned)bytes <= RA_V1_NES_TRIGGER_BYTES ?
                   (size_t)bytes : 0;
        }
        if (*cursor != '_' && *cursor != 'S' && *cursor != 's') return 0;
        ++cursor;
    }
    return 0;
}

size_t ra_v1_nes_trigger_size(const char *condition, size_t length,
                             unsigned declared_features)
{
    if (declared_features == RA_V1_AUTHORIZED_DIRECT)
        return condition ? authorized_size(condition, length) : 0;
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
