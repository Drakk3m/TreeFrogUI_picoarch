#define _POSIX_C_SOURCE 200809L
#include "ra_v1_progress.h"

#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#ifdef RA_LAB_HOST
extern unsigned char *SHA256(const unsigned char *, size_t, unsigned char *);
#else
#include <openssl/sha.h>
#endif

enum { SCOPE_CAP = 1024, ID_CAP = 64, LINE_CAP = 384 };

struct writer {
    char *data;
    size_t size;
    size_t used;
};

static bool append(struct writer *writer, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int length = vsnprintf(writer->data + writer->used, writer->size - writer->used, format, args);
    va_end(args);
    if (length < 0 || (size_t)length >= writer->size - writer->used) return false;
    writer->used += (size_t)length;
    return true;
}

void ra_v1_progress_digest(const char *data, size_t size, char hex[65])
{
    unsigned char output[32];
    SHA256((const unsigned char *)data, size, output);
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < sizeof output; ++i) {
        hex[i * 2] = digits[output[i] >> 4];
        hex[i * 2 + 1] = digits[output[i] & 15];
    }
    hex[64] = '\0';
}

bool ra_v1_progress_event_id(const char *scope, const char *id, char hex[65])
{
    char identity[SCOPE_CAP + ID_CAP + 64];
    int size = snprintf(identity, sizeof identity, "{\"achievement_id\":\"%s\",\"scope\":%s}",
                        id, scope);
    if (size < 0 || (size_t)size >= sizeof identity) return false;
    ra_v1_progress_digest(identity, (size_t)size, hex);
    return true;
}

static enum ra_v1_write_result save(const struct ra_v1_progress *state, uint32_t generation)
{
    const char prefix[] = "{\"kind\":\"progress\",\"payload\":";
    size_t capacity = 256 + strlen(state->scope) + (size_t)state->count * LINE_CAP;
    struct writer document = {malloc(capacity), capacity, 0};
    if (!document.data) return RA_V1_WRITE_FAILED;
    bool ok = append(&document, "%s{\"events\":[", prefix);
    bool first = true;
    for (unsigned i = 0; ok && i < state->count; ++i) {
        const struct ra_v1_record *record = &state->records[i];
        if (!record->present) continue;
        char event_id[65];
        ok = ra_v1_progress_event_id(state->scope, state->ids[i], event_id) &&
             append(&document, "%s{\"achievement_id\":\"%s\",", first ? "" : ",", state->ids[i]);
        if (ok && *record->core)
            ok = append(&document, "\"core_sha256\":\"%s\",", record->core);
        ok = ok && append(&document, "\"event_id\":\"%s\",\"state\":\"unlocked\","
                         "\"timestamp_status\":\"%s\",", event_id, record->time ? "trusted" : "unknown");
        if (ok && record->time)
            ok = append(&document, "\"unlocked_at\":%" PRIu32 ",", record->time);
        ok = ok && append(&document, "\"verification\":\"local-runtime\"}");
        first = false;
    }
    ok = ok && append(&document, "],\"generation\":%" PRIu32 ",\"scope\":%s}", generation, state->scope);
    if (ok) {
        char hash[65];
        size_t offset = sizeof prefix - 1;
        ra_v1_progress_digest(document.data + offset, document.used - offset, hash);
        ok = append(&document, ",\"sha256\":\"%s\",\"version\":1}", hash);
    }
    enum ra_v1_write_result result = ok ? ra_v1_replace_slot(state->directory,
        state->next_slot, document.data, document.used) : RA_V1_WRITE_FAILED;
    free(document.data);
    return result;
}

static bool absent(int directory, const char *name)
{
    struct stat info;
    return fstatat(directory, name, &info, AT_SYMLINK_NOFOLLOW) != 0 && errno == ENOENT;
}

enum ra_v1_write_result ra_v1_progress_create(struct ra_v1_progress *state, int directory,
    const char *scope, const char *const *ids, unsigned count)
{
    *state = (struct ra_v1_progress){.directory = -1};
    if (!scope || strnlen(scope, SCOPE_CAP) >= SCOPE_CAP || !ids || !count ||
        count > RA_V1_ACHIEVEMENTS || !absent(directory, "a.json") || !absent(directory, "b.json"))
        return RA_V1_WRITE_FAILED;
    for (unsigned i = 0; i < count; ++i) {
        if (!ids[i] || strspn(ids[i], "0123456789abcdefghijklmnopqrstuvwxyz") == 0 || strnlen(ids[i], ID_CAP + 1) > ID_CAP ||
            strspn(ids[i], "0123456789abcdefghijklmnopqrstuvwxyz._-") != strlen(ids[i]) ||
            (i && strcmp(ids[i - 1], ids[i]) >= 0))
            return RA_V1_WRITE_FAILED;
    }
    *state = (struct ra_v1_progress){.directory = directory, .scope = scope, .ids = ids, .count = count, .next_slot = 'a'};
    enum ra_v1_write_result result = save(state, 0);
    if (result == RA_V1_WRITE_DURABLE) state->next_slot = 'b';
    else state->directory = -1;
    return result;
}

enum ra_v1_write_result ra_v1_progress_unlock(struct ra_v1_progress *state, const char *id)
{
    if (state->directory < 0 || !id) return RA_V1_WRITE_FAILED;
    if (state->uncertain) return RA_V1_WRITE_UNCERTAIN;
    for (unsigned i = 0; i < state->count; ++i) {
        if (strcmp(id, state->ids[i]) != 0) continue;
        if (state->records[i].present) return RA_V1_WRITE_DURABLE;
        if (state->generation == UINT32_MAX) return RA_V1_WRITE_FAILED;
        state->records[i].present = true;
        enum ra_v1_write_result result = save(state, state->generation + 1);
        if (result == RA_V1_WRITE_DURABLE) {
            ++state->generation;
            state->next_slot = state->next_slot == 'a' ? 'b' : 'a';
        }
        else state->records[i].present = false;
        state->uncertain = result == RA_V1_WRITE_UNCERTAIN;
        return result;
    }
    return RA_V1_WRITE_FAILED;
}
