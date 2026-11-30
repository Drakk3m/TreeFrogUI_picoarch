#define _POSIX_C_SOURCE 200809L
#include "ra_v1_launch.h"
#include "ra_v1_nes.h"
#include "ra_lab.h"

#include <errno.h>
#include <strings.h>
#include <dirent.h>
#include <fcntl.h>
#include <openssl/sha.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <png.h>
#include <zlib.h>
#include <unistd.h>
#include "ra_platform_v1.h"

enum { TOKEN_LIMIT = 2048, DEPTH_LIMIT = 10, SCAN_LIMIT = 4096 };
typedef struct { char *text; unsigned count, end; char type; } Token;
typedef struct {
    char *data;
    Token tokens[TOKEN_LIMIT];
    char *next;
    unsigned used;
    size_t allocated;
} Json;

static void whitespace(Json *j)
{
    j->next += strspn(j->next, " \r\n\t");
}

static bool parse(Json *j, unsigned depth)
{
    whitespace(j);
    if (depth > DEPTH_LIMIT || j->used == TOKEN_LIMIT || !*j->next) return false;
    Token *t = &j->tokens[j->used++];
    char first = *j->next++;
    t->type = first;
    if (first == '{' || first == '[') {
        char last = first == '{' ? '}' : ']';
        whitespace(j);
        if (*j->next != last) {
            for (;;) {
                if (first == '{') {
                    if (*j->next != '"') return false;
                    unsigned key = j->used;
                    if (!parse(j, depth + 1)) return false;
                    for (unsigned i = (unsigned)(t - j->tokens) + 1; i < key;
                         i += 1 + j->tokens[i + 1].end)
                        if (!strcmp(j->tokens[i].text, j->tokens[key].text)) return false;
                    whitespace(j);
                    if (*j->next++ != ':') return false;
                }
                if (!parse(j, depth + 1)) return false;
                ++t->count;
                whitespace(j);
                if (*j->next != ',') break;
                ++j->next;
                whitespace(j);
            }
        }
        if (*j->next++ != last) return false;
    } else if (first == '"') {
        char *out = j->next;
        t->text = out;
        while (*j->next != '"') {
            unsigned char c = (unsigned char)*j->next++;
            if (c == '\\') {
                c = (unsigned char)*j->next++;
                if (c != '"' && c != '\\' && c != '/') return false;
            }
            if (c < 32 || c > 126) return false;
            *out++ = (char)c;
        }
        ++j->next;
        *out = 0;
    } else if (first >= '0' && first <= '9') {
        t->type = '#';
        t->text = j->next - 1;
        j->next += strspn(j->next, "0123456789");
        t->count = (unsigned)(j->next - t->text);
        if (t->count > 10 || (first == '0' && t->count != 1)) return false;
    } else if (first == 't' && !strncmp(j->next, "rue", 3)) {
        j->next += 3;
    } else if (first == 'f' && !strncmp(j->next, "alse", 4)) {
        j->next += 4;
    } else return false;
    t->end = j->used - (unsigned)(t - j->tokens);
    return true;
}

static void discard(Json *j)
{
    if (j) free(j->data);
    free(j);
}

static Json *read_json_limit(int dir, const char *name, size_t limit)
{
    int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    Json *j = NULL;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 1 ||
        (uintmax_t)st.st_size > limit) goto done;
    j = calloc(1, sizeof *j);
    if (!j) goto done;
    size_t size = (size_t)st.st_size;
    j->allocated = size + 1;
    j->data = malloc(size + 1);
    if (!j->data) goto invalid;
    size_t offset = 0;
    while (offset < size) {
        ssize_t got = read(fd, j->data + offset, size - offset);
        if (got <= 0) goto invalid;
        offset += (size_t)got;
    }
    char extra;
    if (read(fd, &extra, 1) != 0 || memchr(j->data, 0, size)) goto invalid;
    j->data[size] = 0;
    j->next = j->data;
    if (!parse(j, 1)) goto invalid;
    whitespace(j);
    if (!*j->next) goto done;
invalid:
    discard(j);
    j = NULL;
done:
    close(fd);
    return j;
}

static Json *read_json(int dir, const char *name)
{
    return read_json_limit(dir, name, RA_V1_DOCUMENT_BYTES);
}

static Token *field(Token *obj, const char *key)
{
    if (!obj || obj->type != '{') return NULL;
    for (Token *t = obj + 1; t < obj + obj->end; t += 1 + t[1].end)
        if (!strcmp(t->text, key)) return t + 1;
    return NULL;
}

static const char *str(Token *obj, const char *key)
{
    Token *t = field(obj, key);
    return t && t->type == '"' ? t->text : "";
}

static uint32_t number(Token *t)
{
    if (!t || t->type != '#') return 0;
    uint64_t value = 0;
    for (unsigned i = 0; i < t->count; ++i) value = value * 10 + (unsigned)(t->text[i] - '0');
    return value <= UINT32_MAX ? (uint32_t)value : 0;
}

static bool shape(Token *t, unsigned count)
{
    return t && t->type == '{' && t->count == count;
}

static bool sized(const char *s, unsigned max)
{
    return *s && strlen(s) <= max;
}

static void hex_sha(const unsigned char bytes[32], char out[65])
{
    for (unsigned i = 0; i < 32; ++i) snprintf(out + i * 2, 3, "%02x", bytes[i]);
}

static void hash_json(SHA256_CTX *ctx, Token *t)
{
    switch (t->type) {
    case '{': {
        SHA256_Update(ctx, "{", 1);
        const char *previous = NULL;
        for (unsigned i = 0; i < t->count; ++i) {
            Token *next = NULL;
            for (Token *k = t + 1; k < t + t->end; k += 1 + k[1].end)
                if ((!previous || strcmp(k->text, previous) > 0) &&
                    (!next || strcmp(k->text, next->text) < 0)) next = k;
            if (i) SHA256_Update(ctx, ",", 1);
            hash_json(ctx, next);
            SHA256_Update(ctx, ":", 1);
            hash_json(ctx, next + 1);
            previous = next->text;
        }
        SHA256_Update(ctx, "}", 1);
        break;
    }
    case '[':
        SHA256_Update(ctx, "[", 1);
        for (Token *v = t + 1; v < t + t->end; v += v->end) {
            if (v != t + 1) SHA256_Update(ctx, ",", 1);
            hash_json(ctx, v);
        }
        SHA256_Update(ctx, "]", 1);
        break;
    case '"':
        SHA256_Update(ctx, "\"", 1);
        for (const char *s = t->text; *s; ++s) {
            if (*s == '"' || *s == '\\') SHA256_Update(ctx, "\\", 1);
            SHA256_Update(ctx, s, 1);
        }
        SHA256_Update(ctx, "\"", 1);
        break;
    case '#': SHA256_Update(ctx, t->text, t->count); break;
    case 't': SHA256_Update(ctx, "true", 4); break;
    case 'f': SHA256_Update(ctx, "false", 5); break;
    }
}

static void hash_token(Token *t, char out[65])
{
    SHA256_CTX ctx;
    unsigned char hash[32];
    SHA256_Init(&ctx);
    hash_json(&ctx, t);
    SHA256_Final(hash, &ctx);
    hex_sha(hash, out);
}

static Token *payload(Json *j, const char *kind, bool checksum)
{
    if (!j || !shape(j->tokens, checksum ? 4 : 3) ||
        strcmp(str(j->tokens, "kind"), kind) || number(field(j->tokens, "version")) != 1)
        return NULL;
    Token *value = field(j->tokens, "payload");
    if (!value || value->type != '{') return NULL;
    if (checksum) {
        char hash[65];
        hash_token(value, hash);
        if (strcmp(hash, str(j->tokens, "sha256"))) return NULL;
    }
    return value;
}

static bool id(const char *text)
{
    const char *letters = "abcdefghijklmnopqrstuvwxyz0123456789";
    return sized(text, 64) && strchr(letters, *text) &&
        strspn(text, "abcdefghijklmnopqrstuvwxyz0123456789._-") == strlen(text);
}

static bool uuid(const char *text)
{
    if (strlen(text) != 36 || text[14] != '4' || !strchr("89ab", text[19])) return false;
    for (unsigned i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (text[i] != '-') return false;
        } else if (!strchr("0123456789abcdef", text[i])) return false;
    }
    return true;
}

static bool content(Token *t, const char *hash)
{
    return shape(t, 3) && number(field(t, "console_id")) == 7 &&
           !strcmp(str(t, "method"), "raw-sha256-v1") && !strcmp(str(t, "sha256"), hash);
}

static int subdir(int dir, const char *name)
{
    return openat(dir, name, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
}

static int directories(int root, const char *path)
{
    int current = dup(root);
    while (current >= 0 && *path) {
        size_t length = strcspn(path, "/");
        char name[256];
        int next = -1;
        if (length && length < sizeof name) {
            memcpy(name, path, length);
            name[length] = 0;
            next = subdir(current, name);
        }
        close(current);
        current = next;
        path += length;
        if (*path) ++path;
    }
    return current;
}

static DIR *listing(int dir, const char *name)
{
    int fd = subdir(dir, name);
    if (fd < 0) return NULL;
    DIR *result = fdopendir(fd);
    if (!result) close(fd);
    return result;
}

static bool profile(int base, char selected[37])
{
    int dir = directories(base, "players/v1");
    if (dir < 0) return false;
    Json *j = read_json(dir, "selected.json");
    Token *p = payload(j, "selection", false);
    bool valid = shape(p, 1) && uuid(str(p, "profile_id"));
    if (valid) memcpy(selected, str(p, "profile_id"), 37);
    discard(j);
    if (valid) {
        char name[42];
        snprintf(name, sizeof name, "%s.json", selected);
        j = read_json(dir, name);
        p = payload(j, "profile", false);
        unsigned fields = 2;
        if (field(p, "avatar_sha256")) {
            const char *avatar = str(p, "avatar_sha256");
            valid = strlen(avatar) == 64 && strspn(avatar, "0123456789abcdef") == 64;
            ++fields;
        }
        if (field(p, "ra_username")) {
            valid = valid && sized(str(p, "ra_username"), 32);
            ++fields;
        }
        valid = valid && shape(p, fields) && !strcmp(str(p, "profile_id"), selected) &&
            sized(str(p, "display_name"), 64);
        discard(j);
    }
    close(dir);
    return valid;
}

struct ra_v1_package {
    Json *definition;
    unsigned count, features;
    uint32_t revision;
    char profile[37];
    char scope_key[65], scope[640];
    const char *ids[RA_V1_ACHIEVEMENTS];
    struct ra_v1_progress progress;
    struct ra_v1_worker *worker;
    bool initialize_scope;
    size_t trigger_bytes;
    char *titles[RA_V1_ACHIEVEMENTS];
    struct ra_v1_trigger triggers[RA_V1_ACHIEVEMENTS];
};

static int by_id(const void *aa, const void *bb)
{
    const struct ra_v1_trigger *a = aa, *b = bb;
    return strcmp(a->id, b->id);
}

static bool definition(struct ra_v1_package *pkg, Json *j, const char *game,
                       const char *hash, const char *ns, const char *set, uint32_t revision)
{
    Token *p = payload(j, "definition", true);
    Token *key = field(p, "set"), *auth = field(p, "authorization"), *req = field(p, "requires");
    Token *features = field(req, "features"), *rows = field(p, "achievements");
    if (!shape(p, 6) || strcmp(str(p, "game_id"), game) || !content(field(p, "content"), hash) ||
        !shape(key, 3) || strcmp(str(key, "namespace"), ns) || strcmp(str(key, "set_id"), set) ||
        number(field(key, "revision")) != revision || !shape(auth, 3) ||
        strcmp(str(auth, "mode"), "original-local") || !sized(str(auth, "license"), 80) ||
        !sized(str(auth, "provenance"), 240) || !shape(req, 2) ||
        strcmp(str(req, "provider"), "nes-system-ram-v1") || !features || features->type != '[' ||
        !rows || rows->type != '[' || !rows->count || rows->count > RA_V1_ACHIEVEMENTS) return false;
    static const char *names[] = {"byte", "delta", "measured", "reset-if", "hitcount"};
    unsigned mask = 0;
    for (Token *v = features + 1; v < features + features->end; v += v->end) {
        if (v->type != '"') return false;
        unsigned i = 0;
        while (i < sizeof names / sizeof names[0] && strcmp(v->text, names[i])) ++i;
        if (i == sizeof names / sizeof names[0] || (mask & (1u << i))) return false;
        mask |= 1u << i;
    }
    unsigned i = 0;
    size_t budget = 0;
    for (Token *row = rows + 1; row < rows + rows->end; row += row->end, ++i) {
        const char *ach = str(row, "id"), *condition = str(row, "condition");
        if (!shape(row, 2) || !id(ach)) return false;
        size_t size = ra_v1_nes_trigger_size(condition, strlen(condition), mask);
        if (!size || size > RA_V1_NES_SET_BUDGET - budget) return false;
        budget += size;
        pkg->triggers[i] = (struct ra_v1_trigger){.id = ach, .condition = condition, .title = ach};
    }
    qsort(pkg->triggers, rows->count, sizeof pkg->triggers[0], by_id);
    for (i = 1; i < rows->count; ++i)
        if (!strcmp(pkg->triggers[i-1].id, pkg->triggers[i].id)) return false;
    discard(pkg->definition);
    pkg->definition = j;
    pkg->count = rows->count;
    pkg->features = mask;
    pkg->trigger_bytes = budget;
    pkg->revision = revision;
    return true;
}


static bool hex_digest(const char *text)
{
    return strlen(text) == 64 && strspn(text, "0123456789abcdef") == 64;
}

static bool uint32_value(Token *t, uint32_t *value)
{
    if (!t || t->type != '#') return false;
    *value = number(t);
    return *value || (t->count == 1 && *t->text == '0');
}

static int read_progress_slot(int dir, const char *name, const struct ra_v1_package *pkg,
                              struct ra_v1_record *records, uint32_t *generation)
{
    struct stat info;
    if (fstatat(dir, name, &info, AT_SYMLINK_NOFOLLOW) && errno == ENOENT) return 0;
    size_t available = RA_V1_PREP_BYTES - sizeof *pkg - 2 * sizeof(Json) -
        pkg->definition->allocated - (size_t)pkg->count * sizeof(struct ra_v1_record);
    Json *j = read_json_limit(dir, name, available < RA_V1_DOCUMENT_BYTES ? available : RA_V1_DOCUMENT_BYTES);
    Token *p = payload(j, "progress", true);
    Token *scope = field(p, "scope"), *events = field(p, "events");
    char scope_hash[65];
    if (scope) hash_token(scope, scope_hash);
    bool valid = shape(p, 3) && scope && !strcmp(scope_hash, pkg->scope_key) &&
        uint32_value(field(p, "generation"), generation) && events &&
        events->type == '[' && events->count <= pkg->count;
    for (Token *event = valid ? events + 1 : NULL; valid && event < events + events->end; event += event->end) {
        const char *ach = str(event, "achievement_id");
        unsigned i = 0;
        while (i < pkg->count && strcmp(ach, pkg->ids[i])) ++i;
        char expected[65];
        Token *time = field(event, "unlocked_at"), *core = field(event, "core_sha256");
        const char *status = str(event, "timestamp_status");
        uint32_t seconds = 0;
        valid = i < pkg->count && !records[i].present && shape(event, 5 + !!time + !!core) &&
            !strcmp(str(event, "state"), "unlocked") &&
            !strcmp(str(event, "verification"), "local-runtime") &&
            ((time && !strcmp(status, "trusted") && uint32_value(time, &seconds) &&
              seconds >= 946684800u && seconds <= 4102444799u) ||
             (!time && !strcmp(status, "unknown"))) &&
            (!core || hex_digest(str(event, "core_sha256"))) &&
            ra_v1_progress_event_id(pkg->scope, ach, expected) &&
            !strcmp(str(event, "event_id"), expected);
        if (valid) {
            records[i].present = true;
            records[i].time = seconds;
            if (core) memcpy(records[i].core, str(event, "core_sha256"), 65);
        }
    }
    discard(j);
    return valid ? 1 : -1;
}

/* Canonical lexical order places an optional core field before event_id.
 * Remaining fields compare equal after timestamp and core are reconciled. */
static bool preferred(const struct ra_v1_record *a, const struct ra_v1_record *b)
{
    if (!a->present) return false;
    if (!b->present) return true;
    if (a->time != b->time) return a->time && (!b->time || a->time < b->time);
    if (!*a->core != !*b->core) return *a->core != 0;
    return strcmp(a->core, b->core) < 0;
}

static int create_dir(int parent, const char *name)
{
    int fd = subdir(parent, name);
    if (fd >= 0 || errno != ENOENT) return fd;
    if (mkdirat(parent, name, 0700) == 0) {
        if (fsync(parent)) return -1;
    } else if (errno != EEXIST) return -1;
    return subdir(parent, name);
}

static void recover_progress(int base, struct ra_v1_package *pkg)
{
    const char *parts[] = {"progress", "v1", pkg->profile, pkg->scope_key};
    int dir = dup(base);
    for (unsigned i = 0; dir >= 0 && i < sizeof parts / sizeof parts[0]; ++i) {
        int next = create_dir(dir, parts[i]);
        close(dir);
        dir = next;
    }
    if (dir < 0 || flock(dir, LOCK_EX | LOCK_NB)) {
        if (dir >= 0) close(dir);
        fputs("RA-V1: progress directory or writer lease unavailable\n", stderr);
        return;
    }
    struct ra_v1_record *b = calloc(pkg->count, sizeof *b);
    if (!b) { close(dir); return; }
    uint32_t a_gen = 0, b_gen = 0;
    int a_status = read_progress_slot(dir, "a.json", pkg, pkg->progress.records, &a_gen);
    int b_status = read_progress_slot(dir, "b.json", pkg, b, &b_gen);
    if (a_status < 0 || b_status < 0) fputs("RA-V1: corrupt progress slot ignored\n", stderr);
    if (a_status <= 0) memset(pkg->progress.records, 0, sizeof pkg->progress.records);
    if (a_status <= 0 && b_status <= 0 && (a_status < 0 || b_status < 0)) {
        free(b);
        close(dir);
        fputs("RA-V1: progress unknown; corrupt originals preserved\n", stderr);
        return;
    }
    unsigned recovered = 0;
    bool conflict = false;
    for (unsigned i = 0; i < pkg->count; ++i) {
        struct ra_v1_record *a = &pkg->progress.records[i];
        if (b_status > 0) {
            conflict |= a->present != b[i].present;
            if (preferred(&b[i], a)) *a = b[i];
        }
        pkg->triggers[i].durable = a->present;
        recovered += a->present;
    }
    free(b);
    if (a_status > 0 && b_status > 0 && a_gen == b_gen && conflict)
        fputs("RA-V1: same-generation progress conflict merged\n", stderr);
    pkg->progress.directory = dir;
    pkg->progress.scope = pkg->scope;
    pkg->progress.ids = pkg->ids;
    pkg->progress.count = pkg->count;
    bool a_newer = a_status > 0 && (b_status <= 0 || a_gen >= b_gen);
    pkg->progress.generation = a_newer ? a_gen : b_gen;
    pkg->progress.next_slot = a_newer ? 'b' : 'a';
    pkg->initialize_scope = a_status == 0 && b_status == 0;
    if (!pkg->initialize_scope)
        fprintf(stderr, "RA-V1: recovered %u durable unlocks at generation %u\n",
                recovered, (unsigned)pkg->progress.generation);
}

static bool find_identity(int base, const char *rom, const char *hash, const char *file, char game[37])
{
    DIR *list = listing(base, "identities/v1");
    if (!list) return false;
    unsigned visited = 0;
    struct dirent *entry;
    bool clean = true;
    while ((entry = readdir(list))) {
        if (++visited > SCAN_LIMIT) { clean = false; break; }
        if (!uuid(entry->d_name)) continue;
        int dir = subdir(dirfd(list), entry->d_name);
        if (dir < 0) { clean = false; break; }
        Json *j = read_json(dir, file);
        close(dir);
        Token *p = payload(j, "identity", false);
        if (p && !strcmp(str(p, "rom_path"), rom)) {
            clean = !*game && shape(p, 4) && !strcmp(str(p, "game_id"), entry->d_name) &&
                content(field(p, "content"), hash) &&
                ra_platform_v1_bind(str(p, "platform"), rom, 7, false);
            if (clean) memcpy(game, entry->d_name, 37);
        }
        discard(j);
        if (!clean) break;
    }
    closedir(list);
    return clean && *game;
}

static bool find_definition(int base, const char *game, const char *hash, const char *file,
                            struct ra_v1_package *pkg)
{
    DIR *namespaces = listing(base, "definitions/v1");
    if (!namespaces) return false;
    unsigned seen = 0;
    bool clean = true;
    struct dirent *ns;
    while (clean && (ns = readdir(namespaces))) {
        if (++seen > SCAN_LIMIT) { clean = false; break; }
        const char *label = ns->d_name;
        const char *suffix = !strncmp(label, "diagnostic.", 11) ? label + 11 :
                             !strncmp(label, "local.", 6) ? label + 6 : "";
        if (!id(suffix) || strlen(label) > 64) continue;
        DIR *sets = listing(dirfd(namespaces), label);
        if (!sets) { clean = false; break; }
        struct dirent *set;
        while (clean && (set = readdir(sets))) {
            if (++seen > SCAN_LIMIT) { clean = false; break; }
            if (!id(set->d_name)) continue;
            DIR *revisions = listing(dirfd(sets), set->d_name);
            if (!revisions) { clean = false; break; }
            uint32_t highest = 0;
            struct dirent *rev;
            while ((rev = readdir(revisions))) {
                if (++seen > SCAN_LIMIT) { clean = false; break; }
                const char *decimal = rev->d_name;
                if (*decimal == '0' || strspn(decimal, "0123456789") != strlen(decimal) ||
                    strlen(decimal) > 10) continue;
                unsigned long long value = strtoull(decimal, NULL, 10);
                if (!value || value > UINT32_MAX) continue;
                int dir = subdir(dirfd(revisions), decimal);
                if (dir < 0) { clean = false; break; }
                struct stat info;
                if (fstatat(dir, file, &info, AT_SYMLINK_NOFOLLOW) == 0) {
                    if (value > highest) highest = (uint32_t)value;
                } else if (errno != ENOENT) clean = false;
                close(dir);
                if (!clean) break;
            }
            if (clean && highest) {
                if (pkg->definition) clean = false;
                else {
                    char decimal[11];
                    snprintf(decimal, sizeof decimal, "%u", (unsigned)highest);
                    int dir = subdir(dirfd(revisions), decimal);
                    Json *j = dir >= 0 ? read_json(dir, file) : NULL;
                    if (dir >= 0) close(dir);
                    if (!definition(pkg, j, game, hash, label, set->d_name, highest)) {
                        discard(j);
                        clean = false;
                    }
                }
            }
            closedir(revisions);
        }
        closedir(sets);
    }
    closedir(namespaces);
    return clean && pkg->definition;
}

static bool safe_locator(const char *rom)
{
    if (!*rom || strlen(rom) > 512) return false;
    static const char *const reserved[] = {"CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    while (*rom) {
        size_t n = strcspn(rom, "/");
        if (!n || n > 255 || rom[n - 1] == '.' || rom[n - 1] == ' ') return false;
        for (size_t i = 0; i < n; ++i) {
            unsigned char c = (unsigned char)rom[i];
            if (c < 32 || c > 126 || strchr("\\\":<>|?*", c)) return false;
        }
        size_t stem = strcspn(rom, "./");
        for (unsigned i = 0; i < sizeof reserved / sizeof reserved[0]; ++i)
            if (strlen(reserved[i]) == stem && !strncasecmp(rom, reserved[i], stem)) return false;
        rom += n;
        if (*rom && !*++rom) return false;
    }
    return true;
}

void ra_v1_package_free(struct ra_v1_package *package)
{
    if (!package) return;
    ra_v1_worker_stop(package->worker);
    if (package->progress.directory >= 0) close(package->progress.directory);
    for (unsigned i = 0; i < package->count; ++i) {
        free(package->titles[i]);
        free((void *)package->triggers[i].badge_rgb565);
    }
    discard(package->definition);
    free(package);
}

static bool scope_key(struct ra_v1_package *pkg, const char *hash)
{
    Token *def = payload(pkg->definition, "definition", true);
    Token *set = field(def, "set");
    const char *digest = str(pkg->definition->tokens, "sha256");
    int length = snprintf(pkg->scope, sizeof pkg->scope,
        "{\"content\":{\"console_id\":7,\"method\":\"raw-sha256-v1\",\"sha256\":\"%s\"},"
        "\"definition_sha256\":\"%s\",\"profile_id\":\"%s\","
        "\"set\":{\"namespace\":\"%s\",\"revision\":%u,\"set_id\":\"%s\"}}",
        hash, digest, pkg->profile, str(set, "namespace"),
        (unsigned)pkg->revision, str(set, "set_id"));
    if (length < 0 || (size_t)length >= sizeof pkg->scope) return false;
    ra_v1_progress_digest(pkg->scope, (size_t)length, pkg->scope_key);
    return true;
}

static uint32_t big_endian(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static bool bounded_png(const unsigned char *data, size_t size)
{
    const unsigned char signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size < 45 || memcmp(data, signature, sizeof signature) ||
        big_endian(data + 8) != 13 || memcmp(data + 12, "IHDR", 4)) return false;
    uint32_t width = big_endian(data + 16), height = big_endian(data + 20);
    if (!width || !height || width > 64 || height > 64 || data[24] != 8 ||
        (data[25] != 2 && data[25] != 6) || data[26] || data[27] || data[28]) return false;
    bool idat = false;
    for (size_t offset = 8; offset <= size - 12;) {
        uint32_t length = big_endian(data + offset);
        if (length > size - offset - 12 ||
            crc32(0, data + offset + 4, length + 4) != big_endian(data + offset + length + 8))
            return false;
        if (offset == 8) { offset += 25; continue; }
        if (!memcmp(data + offset + 4, "IDAT", 4)) idat = true;
        else return idat && !length && size - offset == 12 &&
            !memcmp(data + offset + 4, "IEND", 4);
        offset += length + 12;
    }
    return false;
}

static uint16_t *badge(int assets, const char *hash)
{
    char name[70];
    snprintf(name, sizeof name, "%s.png", hash);
    int fd = openat(assets, name, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
    if (fd < 0) return NULL;
    struct stat st;
    size_t length = 0;
    unsigned char *source = NULL;
    uint16_t *icon = NULL;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 45 || st.st_size > 128 * 1024) goto done;
    length = (size_t)st.st_size;
    source = malloc(length);
    if (!source) goto done;
    size_t offset = 0;
    while (offset < length) {
        ssize_t got = read(fd, source + offset, length - offset);
        if (got <= 0) goto done;
        offset += (size_t)got;
    }
    char actual[65];
    ra_v1_progress_digest((const char *)source, length, actual);
    if (strcmp(actual, hash) || !bounded_png(source, length)) goto done;
    png_image image = {0};
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_memory(&image, source, length)) {
        png_image_free(&image);
        goto done;
    }
    image.format = PNG_FORMAT_RGBA;
    unsigned char *pixels = malloc(PNG_IMAGE_SIZE(image));
    if (pixels && png_image_finish_read(&image, NULL, pixels, 0, NULL)) {
        icon = malloc(20 * 20 * sizeof *icon);
        if (icon) for (unsigned y = 0; y < 20; ++y) for (unsigned x = 0; x < 20; ++x) {
            const unsigned char *pixel = pixels + 4 * ((y * image.height / 20) * image.width + x * image.width / 20);
            unsigned a = pixel[3];
            unsigned r = (pixel[0] * a + 24 * (255 - a)) / 255;
            unsigned g = (pixel[1] * a + 28 * (255 - a)) / 255;
            unsigned b = (pixel[2] * a + 56 * (255 - a)) / 255;
            icon[y * 20 + x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        }
    }
    free(pixels);
    png_image_free(&image);
done:
    free(source);
    close(fd);
    return icon;
}

static void load_metadata(int base, struct ra_v1_package *pkg, const char *game)
{
    Token *def = field(pkg->definition->tokens, "payload"), *set = field(def, "set");
    char directory[256], name[16];
    snprintf(directory, sizeof directory, "metadata/v1/%s/%s/%s", game,
             str(set, "namespace"), str(set, "set_id"));
    snprintf(name, sizeof name, "%u.json", (unsigned)pkg->revision);
    int root = directories(base, directory);
    if (root < 0) return;
    const size_t available = RA_V1_PREP_BYTES - sizeof *pkg - 2 * sizeof(Json) - pkg->definition->allocated;
    Json *j = read_json_limit(root, name, available < RA_V1_DOCUMENT_BYTES ? available : RA_V1_DOCUMENT_BYTES);
    close(root);
    Token *p = payload(j, "metadata", false);
    Token *metadata_set = field(p, "set"), *rows = field(p, "achievements");
    Token *only = field(p, "metadata_only");
    const char *source = str(p, "source");
    bool valid = shape(p, 5) && shape(metadata_set, 3) && only && only->type == 't' &&
        (!strcmp(source, "original-local") || !strcmp(source, "authorized-metadata")) &&
        !strcmp(str(p, "game_id"), game) && !strcmp(str(metadata_set, "namespace"), str(set, "namespace")) &&
        !strcmp(str(metadata_set, "set_id"), str(set, "set_id")) &&
        number(field(metadata_set, "revision")) == pkg->revision && rows &&
        rows->type == '[' && rows->count == pkg->count;
    char hashes[RA_V1_ACHIEVEMENTS][65];
    memset(hashes, 0, sizeof hashes);
    for (Token *row = valid ? rows + 1 : NULL; valid && row < rows + rows->end; row += row->end) {
        unsigned i = 0;
        while (i < pkg->count && strcmp(pkg->ids[i], str(row, "id"))) ++i;
        Token *asset = field(row, "badge_sha256");
        uint32_t points;
        valid = i < pkg->count && !pkg->titles[i] && shape(row, asset ? 5 : 4) &&
            sized(str(row, "title"), 160) && sized(str(row, "description"), 512) &&
            uint32_value(field(row, "points"), &points) && points <= 1000 &&
            (!asset || hex_digest(str(row, "badge_sha256")));
        if (valid) {
            pkg->titles[i] = strdup(str(row, "title"));
            valid = pkg->titles[i] != NULL;
            if (asset) memcpy(hashes[i], str(row, "badge_sha256"), 65);
        }
    }
    discard(j);
    if (!valid) {
        for (unsigned i = 0; i < pkg->count; ++i) {
            free(pkg->titles[i]);
            pkg->titles[i] = NULL;
        }
        return;
    }
    int assets = directories(base, "assets/v1");
    size_t artwork_budget = available > 160u * 1024u ? available - 160u * 1024u : 0;
    unsigned loaded = 0;
    for (unsigned i = 0; i < pkg->count; ++i) {
        pkg->triggers[i].title = pkg->titles[i];
        if (assets >= 0 && *hashes[i] && artwork_budget >= 800) {
            pkg->triggers[i].badge_rgb565 = badge(assets, hashes[i]);
            if (pkg->triggers[i].badge_rgb565) { artwork_budget -= 800; ++loaded; }
        }
    }
    if (assets >= 0) close(assets);
    fprintf(stderr, "RA-V1: notification metadata ready (%u badges)\n", loaded);
}

struct ra_v1_package *ra_v1_package_open(const char *root, const char *rom, const char *sha256)
{
    if (!root || !rom || !sha256 || strlen(sha256) != 64 ||
        strspn(sha256, "0123456789abcdef") != 64) return NULL;
    size_t root_length = strlen(root);
    if (strncmp(root, rom, root_length) || rom[root_length] != '/') return NULL;
    rom += root_length + 1;
    if (!safe_locator(rom) || !ra_platform_v1_bind("fc", rom, 7, false)) return NULL;
    int root_dir = open(root, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (root_dir < 0) return NULL;
    int base = directories(root_dir, "cubegm/enhanced/ra");
    close(root_dir);
    if (base < 0) return NULL;
    char serialized[160], key[65], file[70], game[37] = "";
    unsigned char hash[32];
    int n = snprintf(serialized, sizeof serialized,
        "{\"console_id\":7,\"method\":\"raw-sha256-v1\",\"sha256\":\"%s\"}", sha256);
    SHA256((const unsigned char *)serialized, (size_t)n, hash);
    hex_sha(hash, key);
    snprintf(file, sizeof file, "%s.json", key);
    struct ra_v1_package *pkg = calloc(1, sizeof *pkg);
    if (pkg) pkg->progress.directory = -1;
    const char *failure = NULL;
    if (!pkg || !find_identity(base, rom, sha256, file, game)) failure = "identity absent or invalid";
    else if (!profile(base, pkg->profile)) failure = "selected profile absent or invalid";
    else if (!find_definition(base, game, sha256, file, pkg)) failure = "definition absent, invalid or ambiguous";
    else if (!scope_key(pkg, sha256)) failure = "cannot establish progress scope";
    else {
        for (unsigned i = 0; i < pkg->count; ++i) pkg->ids[i] = pkg->triggers[i].id;
        recover_progress(base, pkg);
        load_metadata(base, pkg, game);
    }
    close(base);
    if (failure) {
        fprintf(stderr, "RA-V1: %s\n", failure);
        ra_v1_package_free(pkg);
        return NULL;
    }
    fprintf(stderr, "RA-V1: verified %u definitions at revision %u\n", pkg->count, (unsigned)pkg->revision);
    return pkg;
}

static bool observed(void *context, const char *id)
{
    struct ra_v1_package *pkg = context;
    fprintf(stderr, "RA-V1: observed unlock %s\n", id);
    if (!pkg->worker) fputs("RA-V1: unlock unsaved; storage unavailable\n", stderr);
    return ra_v1_worker_queue(pkg->worker, id);
}

bool ra_v1_package_activate(struct ra_v1_package *package, const char *core_sha256, size_t ram_size)
{
    bool active = package && ra_lab_open_v1(core_sha256, ram_size, package->triggers,
        package->count, package->features, observed, package);
    if (!active) return false;
    if (package->initialize_scope) {
        int dir = package->progress.directory;
        enum ra_v1_write_result outcome = ra_v1_progress_create(&package->progress, dir,
            package->scope, package->ids, package->count);
        if (outcome != RA_V1_WRITE_DURABLE) {
            close(dir);
            fprintf(stderr, "RA-V1: initial scope %s\n",
                    outcome == RA_V1_WRITE_UNCERTAIN ? "uncertain" : "unsaved");
        } else fputs("RA-V1: initialized durable empty scope\n", stderr);
    }
    if (package->progress.directory >= 0)
        package->worker = ra_v1_worker_start(&package->progress);
    ra_lab_set_status(ra_v1_worker_status, package->worker);
    fprintf(stderr, "RA-V1: external package active; definition storage %zu bytes; "
                    "rcheevos trigger preflight %zu bytes\n",
            sizeof(Json) + package->definition->allocated, package->trigger_bytes);
    return true;
}
