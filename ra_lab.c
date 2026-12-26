#define _POSIX_C_SOURCE 200809L
#include "ra_lab.h"
#include "ra_v1_nes.h"
#include "rc_runtime.h"
#include "rc_runtime_types.h"
#include "rc_error.h"
#ifdef RA_LAB_HOST
extern unsigned char *SHA256(const unsigned char *, size_t, unsigned char *);
#else
#include <openssl/sha.h>
#endif
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef LAB_DIR
#define LAB_DIR "/mnt/sdcard/cubegm/enhanced/ra/local/r36sx-lab"
#endif
static const char original_progress[] = LAB_DIR "/progress.v1";
static const char readable_progress[] = LAB_DIR "/progress-readable.v1";
static const char *progress = original_progress;
static const char original_hash[] =
    "d3e2e7b3f200dddd483904b91caa0baaa2970a3e413614cd4df9cfb9098b54ac";
static const char expected_hash[] =
    "469640e879ec66ed7c8bbaafbdbf6d11096abe5b7b8ec2f6501fdfe4bb4cb8f8";
static const char *const conditions[] = {
    "0xH0010>=1",
    "M:0xH0010>=10",
    "0xH0011=2_d0xH0011=1",
    "0xH0014>d0xH0014.5.",
    "R:0xH0018=1_0xH0014>d0xH0014.3.",
    "0xH0011>=3_0xH0010>=20_0xH0012=100",
};
static const char *const popup_titles[] = {
    "First Coin", "Coin Collector", "Next Chapter",
    "Monster Hunter", "Untouchable", "Laboratory Master"
};
enum { COUNT = 6, NES_RAM_SIZE = 2048, ROM_MAX = 65536 };
static char identity[65];
static unsigned durable, emitted;
static rc_runtime_t runtime;
static bool active;
static const struct ra_v1_trigger *general;
static size_t general_count;
static ra_v1_unlock_callback general_save;
static void *general_context;
static enum ra_v1_event_state (*general_status)(void *, const char *);
static void *general_status_context;
static bool general_seen[RA_V1_ACHIEVEMENTS], general_durable[RA_V1_ACHIEVEMENTS];
static unsigned warmup, head, size;
static unsigned queue[RA_V1_POPUP_QUEUE];
enum { SLIDE_MS = 220, POPUP_MS = 2250 };
static uint64_t popup_end;
static unsigned tone_sample;
static uint32_t peek(uint32_t address, uint32_t bytes, void *userdata) {
    const uint8_t *memory = userdata;
    if (!memory || bytes < 1 || bytes > 4 || address >= NES_RAM_SIZE ||
        bytes > NES_RAM_SIZE - address) return 0;
    uint32_t value = 0;
    for (uint32_t i = 0; i < bytes; i++) value |= (uint32_t)memory[address+i] << (i*8);
    return value;
}
static int address_valid(uint32_t address) {
    return address >= 0x10 && address <= 0x18;
}

/* rcheevos shares memory references between achievements. Hold every event
 * until the entire frame has finished reading. A bad read invalidates this
 * runtime instance, including its shared delta/prior state and hit counters. */
struct checked_frame {
    const uint8_t *ram;
    size_t bytes;
    ra_v1_read_callback read;
    void *context;
    bool invalid;
    uint32_t address, width;
};
static bool frame_unlocks[RA_V1_ACHIEVEMENTS];

static uint32_t checked_peek(uint32_t address, uint32_t width, void *context)
{
    struct checked_frame *frame = context;
    uint32_t value;
    if (frame->invalid) return 0;
    if (frame->read ? frame->read(frame->context, address, width, &value) :
        ra_v1_nes_read(frame->ram, frame->bytes, address, width, &value)) return value;
    frame->invalid = true;
    frame->address = address;
    frame->width = width;
    return 0;
}

static void stage_unlock(const rc_runtime_event_t *event)
{
    if (event->type == RC_RUNTIME_EVENT_ACHIEVEMENT_TRIGGERED &&
        event->id && event->id <= general_count)
        frame_unlocks[event->id - 1] = true;
}

static bool save_progress(unsigned mask) {
    char temporary[4096];
    if (snprintf(temporary, sizeof temporary, "%s.XXXXXX", progress) >= (int)sizeof temporary)
        return false;
    char directory[sizeof temporary];
    strcpy(directory, progress);
    char *slash = strrchr(directory, '/');
    if (!slash) strcpy(directory, ".");
    else if (slash == directory) slash[1] = '\0';
    else *slash = '\0';
    int parent = open(directory, O_RDONLY | O_DIRECTORY);
    if (parent < 0) return false;
    if (fsync(parent)) {
        close(parent);
        return false;
    }
    int fd = mkstemp(temporary);
    if (fd < 0) {
        close(parent);
        return false;
    }
    FILE *fp = fdopen(fd, "w");
    bool ok = fp && fprintf(fp, "R36SX-LAB-PROGRESS 1\nlocal-player\nr36sx-lab\nNES\n%s\n1\n%02x\n",
                           identity, mask) > 0 && fflush(fp) == 0 && fsync(fd) == 0;
    if (fp) { if (fclose(fp)) ok = false; }
    else close(fd);
    if (ok && rename(temporary, progress) == 0)
        ok = fsync(parent) == 0;
    else {
        unlink(temporary);
        ok = false;
    }
    close(parent);
    return ok;
}
static FILE *open_regular(const char *path, size_t limit) {
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return NULL;
    struct stat info;
    FILE *file = fstat(fd, &info) == 0 && S_ISREG(info.st_mode) &&
                 info.st_size >= 0 && (uintmax_t)info.st_size <= limit ? fdopen(fd, "rb") : NULL;
    if (!file) close(fd);
    return file;
}
static unsigned load_progress(void) {
    FILE *fp = open_regular(progress, 159);
    if (!fp) return 0;
    char expected[160], data[160];
    int n = snprintf(expected, sizeof expected,
                     "R36SX-LAB-PROGRESS 1\nlocal-player\nr36sx-lab\nNES\n%s\n1\n", identity);
    size_t length = fread(data, 1, sizeof data - 1, fp);
    fclose(fp);
    data[length] = 0;
    unsigned mask;
    int used = 0;
    if (n < 0 || strncmp(data, expected, (size_t)n) || length != (size_t)n + 3 ||
        sscanf(data + n, "%2x%n", &mask, &used) != 1 || used != 2 ||
        data[n+2] != '\n' || mask >= (1u << COUNT)) return 0;
    return mask;
}

static uint64_t ticks_ms(void) {
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value)) return 0;
    return (uint64_t)value.tv_sec * 1000 + value.tv_nsec / 1000000;
}

static void unlock(const rc_runtime_event_t *event) {
    if (event->type != RC_RUNTIME_EVENT_ACHIEVEMENT_TRIGGERED || !event->id) return;
    if (general) {
        size_t index = event->id - 1;
        if (index >= general_count || general_seen[index]) return;
        general_seen[index] = true;
        general_durable[index] = general_save(general_context, general[index].id);
        fprintf(stderr, "RA-V1: %s [%s]\n", general[index].id,
                general_durable[index] ? "local saved" : "local pending");
        if (size < RA_V1_POPUP_QUEUE) queue[(head + size++) % RA_V1_POPUP_QUEUE] = (unsigned)index;
        return;
    }
    if (event->id > COUNT) return;
    unsigned index = event->id - 1, bit = 1u << index;
    if ((durable | emitted) & bit) return;
    emitted |= bit;
    if (save_progress(durable | bit)) durable |= bit;
    fprintf(stderr, "RA-LAB: %s [%s]\n", popup_titles[index],
            durable & bit ? "local saved" : "local unsaved");
    if (size < RA_V1_POPUP_QUEUE) queue[(head + size++) % RA_V1_POPUP_QUEUE] = index;
}

static bool lines_match(void) {
    FILE *fp = open_regular(LAB_DIR "/lab.def", 1024);
    if (!fp) return false;
    const char *headers[] = {"R36SX-LAB-DEF 1", "r36sx-lab", "NES", identity};
    bool valid = true;
    for (unsigned i = 0; valid && i < COUNT + 4; i++) {
        const char *expected = i < 4 ? headers[i] : conditions[i-4];
        char line[128];
        size_t n = strlen(expected);
        valid = fgets(line, sizeof line, fp) && strlen(line) == n + 1 && !memcmp(line, expected, n) &&
                line[n] == '\n' && line[n+1] == '\0';
    }
    valid = valid && fgetc(fp) == EOF && !ferror(fp);
    fclose(fp);
    return valid;
}

void ra_lab_open(const char *core, const void *data, size_t bytes, const char *loaded_path) {
    ra_lab_close();
    const char *name = core ? strrchr(core, '/') : NULL;
    name = name ? name + 1 : core;
    if (!name || strcmp(name, "fceumm_libretro.so")) return;
    enum { LAB_ROM_BYTES = 24592 };
    unsigned char hash[32];
    if (data) {
        if (bytes != LAB_ROM_BYTES) return;
        SHA256(data, bytes, hash);
    } else {
        if (!loaded_path || bytes != 0) return;
        /* Full-path cores open the effective path themselves. Verify that
         * path, including a content-patched temporary file if present. */
        FILE *file = open_regular(loaded_path, LAB_ROM_BYTES);
        if (!file) return;
        unsigned char *rom = malloc(LAB_ROM_BYTES);
        bool read_ok = rom && fread(rom, 1, LAB_ROM_BYTES, file) == LAB_ROM_BYTES &&
                       fgetc(file) == EOF && !ferror(file);
        fclose(file);
        if (read_ok) SHA256(rom, LAB_ROM_BYTES, hash);
        free(rom);
        if (!read_ok) return;
    }
    for (size_t i = 0; i < sizeof hash; i++) snprintf(identity + i*2, 3, "%02x", hash[i]);
    bool original = !strcmp(identity, original_hash);
    if ((!original && strcmp(identity, expected_hash)) || !lines_match()) return;
    progress = original_progress;
    durable = load_progress();
    if (!original) {
        progress = readable_progress;
        durable |= load_progress();
    }
    rc_runtime_init(&runtime);
    active = true;
    for (unsigned i = 0; i < COUNT; i++) {
        if (!(durable & (1u << i)) &&
            rc_runtime_activate_achievement(&runtime, i + 1, conditions[i], NULL, 0) != RC_OK) {
            ra_lab_close();
            return;
        }
    }
    rc_runtime_validate_addresses(&runtime, unlock, address_valid);
    warmup = 6;
    fprintf(stderr, "RA-LAB: loaded; durable mask %02x\n", durable);
}

bool ra_lab_open_v1(const char *verified_core_digest, size_t ram_size,
                    const struct ra_v1_trigger *ordered, size_t count,
                    ra_v1_unlock_callback save, void *context) {
    if (!ra_v1_nes_provider(verified_core_digest, 7, ram_size)) {
        ra_lab_close();
        return false;
    }
    return ra_lab_open_mapped(ordered, count, save, context);
}

bool ra_lab_open_mapped(const struct ra_v1_trigger *ordered, size_t count,
                        ra_v1_unlock_callback save, void *context)
{
    ra_lab_close();
    if (!ordered || !count || count > sizeof general_seen / sizeof general_seen[0] || !save)
        return false;

    size_t allocation = 0;
    for (size_t i = 0; i < count; ++i) {
        const struct ra_v1_trigger *trigger = &ordered[i];
        if (!trigger->id || !trigger->condition || !trigger->title ||
            (i && strcmp(ordered[i - 1].id, trigger->id) >= 0)) return false;
        size_t length = strnlen(trigger->condition, RA_V1_CONDITION_BYTES + 1);
        int bytes = ra_v1_nes_trigger_size(trigger->condition, length,
            RA_V1_NES_SET_BUDGET - allocation);
        if (bytes < 0) return false;
        allocation += bytes;
    }

    rc_runtime_init(&runtime);
    active = true;
    for (size_t i = 0; i < count; ++i) {
        if (!ordered[i].durable &&
            rc_runtime_activate_achievement(&runtime, i + 1, ordered[i].condition, NULL, 0) != RC_OK) {
            ra_lab_close();
            return false;
        }
        general_seen[i] = ordered[i].durable;
        general_durable[i] = ordered[i].durable;
    }
    general = ordered;
    general_count = count;
    general_save = save;
    general_context = context;
    warmup = 6;
    return true;
}

void ra_lab_set_status(enum ra_v1_event_state (*status)(void *, const char *), void *context)
{
    general_status = status;
    general_status_context = context;
}

void ra_lab_close(void) {
    if (active) rc_runtime_destroy(&runtime);
    active = false;
    general = NULL;
    general_count = 0;
    general_save = NULL;
    general_context = NULL;
    general_status = NULL;
    general_status_context = NULL;
    durable = emitted = head = size = warmup = 0;
    popup_end = 0;
    tone_sample = 0;
}

void ra_lab_discontinuity(void) {
    if (!active) return;
    rc_runtime_reset(&runtime);
    warmup = 6;
}

static void tick(const void *ram, size_t bytes, ra_v1_read_callback read, void *context)
{
    if (!active) return;
    if (general && !read && (!ram || bytes != RA_V1_NES_RAM_SIZE)) {
        fprintf(stderr, "RA-V1: live NES RAM no longer matches the provider\n");
        ra_lab_close();
        return;
    }
    if (warmup) --warmup;
    else if (general) {
        struct checked_frame frame = { .ram = ram, .bytes = bytes, .read = read, .context = context };
        memset(frame_unlocks, 0, general_count * sizeof frame_unlocks[0]);
        rc_runtime_do_frame(&runtime, stage_unlock, checked_peek, &frame, NULL);
        if (frame.invalid) {
            fprintf(stderr, "RA-V1: invalid provider read at 0x%08x width %u; evaluator disabled for this launch\n",
                    (unsigned)frame.address, (unsigned)frame.width);
            ra_lab_close();
            return;
        }
        /* rcheevos iterates its achievement list in reverse activation order. */
        for (size_t i = general_count; i > 0; --i) {
            if (!frame_unlocks[i - 1]) continue;
            rc_runtime_event_t event = { .id = (uint32_t)i,
                .type = RC_RUNTIME_EVENT_ACHIEVEMENT_TRIGGERED };
            unlock(&event);
        }
    } else if (ram && bytes == NES_RAM_SIZE && (durable | emitted) != 63)
        rc_runtime_do_frame(&runtime, unlock, peek, (void *)ram, NULL);
    if (!size) return;
    uint64_t now = ticks_ms();
    if (popup_end && popup_end <= now) {
        head = (head + 1) % RA_V1_POPUP_QUEUE;
        --size;
        popup_end = 0;
    }
    if (size && !popup_end) {
        popup_end = now + POPUP_MS;
        tone_sample = 1;
    }
}

void ra_lab_tick(const void *ram, size_t bytes)
{
    tick(ram, bytes, NULL, NULL);
}

void ra_lab_tick_mapped(ra_v1_read_callback read, void *context)
{
    tick(NULL, 0, read, context);
}

bool ra_lab_active(void) { return active; }

bool ra_lab_notification(void) {
    return active && popup_end != 0;
}

static void text(uint16_t *pixels, int width, int x, int y,
                 const char *label, const unsigned char *font, uint16_t color) {
    for (; *label && x < width; ++label, x += 8) {
        unsigned char glyph = (unsigned char)*label;
        if (glyph >= 128) glyph = '?';
        for (int row = 0; row < 8; row++)
            for (int column = 0; column < 8 && x + column < width; column++)
                if (font[glyph * 8 + row] & (0x80 >> column))
                    pixels[(y + row) * width + x + column] = color;
    }
}

void ra_lab_draw(uint16_t *pixels, int width, int height, const unsigned char *font) {
    if (!ra_lab_notification() || width < 212 || height < 40) return;
    unsigned index = queue[head];
    bool saved = general ? general_durable[index] : (durable & (1u << index)) != 0;
    enum ra_v1_event_state status = saved ? RA_V1_EVENT_DURABLE : RA_V1_EVENT_PENDING;
    if (general && general_status)
        status = general_status(general_status_context, general[index].id);
    const uint16_t *badge = general ? general[index].badge_rgb565 : NULL;
    uint16_t accent = status == RA_V1_EVENT_DURABLE ? 0x07E0 :
                      status == RA_V1_EVENT_PENDING ? 0xFFE0 : 0xF9E0;
    char label[32];
    int capacity = (width - 40) / 8;
    if (capacity >= (int)sizeof label) capacity = sizeof label - 1;
    snprintf(label, sizeof label, "%.*s", capacity,
             general ? general[index].title : popup_titles[index]);
    uint64_t now = ticks_ms();
    unsigned remaining = popup_end > now ? (unsigned)(popup_end - now) : 0;
    if (remaining > POPUP_MS) remaining = POPUP_MS;
    unsigned age = POPUP_MS - remaining;
    unsigned phase = age < remaining ? age : remaining;
    if (phase > SLIDE_MS) phase = SLIDE_MS;
    unsigned inv = SLIDE_MS - phase;
    int box_width = 40 + (int)strlen(label) * 8;
    int left = width - box_width +
        (int)((unsigned)box_width * inv * inv / (SLIDE_MS * SLIDE_MS));
    for (int y = 0; y < 32; y++) {
        static const int inset[] = {8, 6, 4, 3, 2, 1, 1, 0};
        int edge = y < 16 ? y : 31 - y;
        int start = edge < 8 ? inset[edge] : 0;
        for (int x = start; x < box_width && left + x < width; x++)
            pixels[(y + 8) * width + left + x] =
                edge == 0 || x == start ? (general ? accent : 0xB67E) : 0x18E7;
    }
    static const uint16_t badge_colors[] = {0xFDC4,0x47B9,0x9CDF,0x85F1,0xFF2C,0xE43B};
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 20 && left + 9 + x < width; x++)
            if (badge || (x + y >= 5 && x + y < 34 && x - y < 15 && y - x < 15))
                pixels[(y + 14) * width + left + 9 + x] =
                    badge ? badge[y * 20 + x] :
                    general ? accent : saved ? badge_colors[index % COUNT] : 0x7BEF;
    char digit[2] = {general ? (status == RA_V1_EVENT_DURABLE ? '+' :
        status == RA_V1_EVENT_PENDING ? '.' : status == RA_V1_EVENT_UNCERTAIN ? '?' : '!') :
        (char)('1' + index), 0};
    if (!badge || status != RA_V1_EVENT_DURABLE)
        text(pixels, width, left + 15, 20, digit, font, badge ? 0xFFFF : 0x0841);
    text(pixels, width, left + 35, 20, label, font, 0xFFFF);
}

static int16_t saturated(int value) {
    if (value > 32767) return 32767;
    if (value < -32768) return -32768;
    return (int16_t)value;
}

void ra_lab_mix(int16_t *left, int16_t *right, unsigned rate) {
    if (!tone_sample || rate < 8000 || rate > 192000) return;
    unsigned duration = rate * 18 / 100;
    unsigned offset = tone_sample++ - 1;
    if (offset >= duration) { tone_sample = 0; return; }
    unsigned frequency = offset < duration / 2 ? 660 : 880;
    unsigned phase = (offset * frequency * 4 / rate) % 4;
    unsigned attack = rate / 100;
    unsigned gain = offset < attack ? offset * 1500 / attack
                                   : (duration - offset) * 1500 / duration;
    int wave = phase < 2 ? (int)gain : -(int)gain;
    *left = saturated(*left + wave);
    *right = saturated(*right + wave);
}
