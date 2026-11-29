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
#include <unistd.h>
#include "ra_platform_v1.h"

enum { TOKEN_LIMIT = 2048, DEPTH_LIMIT = 10, SCAN_LIMIT = 4096 };
typedef struct { char *text; unsigned count, end; char type; } Token;
typedef struct {
    char *data;
    Token tokens[TOKEN_LIMIT];
    char *next;
    unsigned used;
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

static Json *read_json(int dir, const char *name)
{
    int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    Json *j = NULL;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 1 ||
        (uintmax_t)st.st_size > RA_V1_DOCUMENT_BYTES) goto done;
    j = calloc(1, sizeof *j);
    if (!j) goto done;
    size_t size = (size_t)st.st_size;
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
        pkg->triggers[i] = (struct ra_v1_trigger){ach, condition, ach, false};
    }
    qsort(pkg->triggers, rows->count, sizeof pkg->triggers[0], by_id);
    for (i = 1; i < rows->count; ++i)
        if (!strcmp(pkg->triggers[i-1].id, pkg->triggers[i].id)) return false;
    discard(pkg->definition);
    pkg->definition = j;
    pkg->count = rows->count;
    pkg->features = mask;
    pkg->revision = revision;
    return true;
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
    if (package) discard(package->definition);
    free(package);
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
    const char *failure = NULL;
    if (!pkg || !find_identity(base, rom, sha256, file, game)) failure = "identity absent or invalid";
    else if (!profile(base, pkg->profile)) failure = "selected profile absent or invalid";
    else if (!find_definition(base, game, sha256, file, pkg)) failure = "definition absent, invalid or ambiguous";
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
    (void)context;
    fprintf(stderr, "RA-V1: observed unlock %s (session only)\n", id);
    return false;
}

bool ra_v1_package_activate(struct ra_v1_package *package, const char *core_sha256, size_t ram_size)
{
    bool active = package && ra_lab_open_v1(core_sha256, ram_size, package->triggers,
        package->count, package->features, observed, NULL);
    if (active) fprintf(stderr, "RA-V1: external package active\n");
    return active;
}
