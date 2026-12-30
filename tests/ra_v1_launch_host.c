/* Headless adapter. Real content loader, real emulator and real evaluator. */
#include <stdarg.h>
#include <time.h>
#include "core.h"
#include "ra_lab.h"
#include "ra_v1_snapshot.h"
#include <errno.h>
#include "rc_runtime.h"
#include <malloc.h>
#include <inttypes.h>
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char core_name[MAX_PATH] = "fceumm";
static unsigned buttons;
int plat_reinit(void) { return 0; }
void dbg_log(const char *fmt, ...) { (void)fmt; }
void core_log_cb(enum retro_log_level level, const char *fmt, ...) {
    (void)level; va_list args; va_start(args, fmt); vfprintf(stderr, fmt, args); va_end(args);
}
static bool env(unsigned command, void *value)
{
    if (core_ra_buffer_environment(command, value)) return true;
    if (command == RETRO_ENVIRONMENT_GET_CAN_DUPE) {
        *(bool *)value = true;
        return true;
    }
    if (command == RETRO_ENVIRONMENT_GET_LOG_INTERFACE) {
        ((struct retro_log_callback *)value)->log = core_log_cb;
        return true;
    }
    return command == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT ||
        command == RETRO_ENVIRONMENT_SET_MEMORY_MAPS;
}
static uint32_t picture;
static bool nonblank;
static unsigned video_width, video_height;
static void video(const void *p, unsigned w, unsigned h, size_t pitch)
{
    if (!p || !w || !h || pitch < w * 2) return;
    video_width = w;
    video_height = h;
    uint32_t checksum = 2166136261u;
    const uint8_t *data = p;
    unsigned first = data[0] | data[1] << 8;
    bool varied = false;
    for (unsigned y = 0; y < h; ++y)
        for (unsigned x = 0; x < w; ++x) {
            const uint8_t *pixel = data + y * pitch + x * 2;
            unsigned value = pixel[0] | pixel[1] << 8;
            varied |= value != first;
            checksum = (checksum ^ value) * 16777619u;
        }
    picture = checksum;
    nonblank = varied;
}
static void audio(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t batch(const int16_t *p, size_t n) { (void)p; return n; }
static void poll(void) {}
static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id)
{ return !port && device == RETRO_DEVICE_JOYPAD && !index && id < 16 && (buttons & (1u << id)); }
static void advance(unsigned frames)
{
    while (frames--) core_run_forward_frame();
}
static void press(unsigned id)
{
    buttons = 1u << id;
    advance(2);
    buttons = 0;
    advance(3);
}
#define BIND(name) do { current_core.retro_##name = dlsym(handle, "retro_" #name); assert(current_core.retro_##name); } while (0)
#define SET(name, callback) do { void (*set)(retro_##name##_t) = dlsym(handle, "retro_set_" #name); assert(set); set(callback); } while (0)
bool __real_ra_v1_snapshot_open(const char *, struct ra_v1_snapshot *);
bool __wrap_ra_v1_snapshot_open(const char *path, struct ra_v1_snapshot *snapshot)
{
    if (!getenv("RA_TEST_STOCK")) return __real_ra_v1_snapshot_open(path, snapshot);
    *snapshot = (struct ra_v1_snapshot){.fd = -1};
    errno = ENOSYS;
    return false;
}

static uint64_t frame_count, frame_ns;
void __real_rc_runtime_do_frame(rc_runtime_t *, rc_runtime_event_handler_t, rc_runtime_peek_t, void *, void *);
static uint64_t monotonic_ns(void)
{
    struct timespec now;
    assert(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
    return (uint64_t)now.tv_sec * 1000000000u + now.tv_nsec;
}

void __wrap_rc_runtime_do_frame(rc_runtime_t *runtime, rc_runtime_event_handler_t handler,
                               rc_runtime_peek_t peek, void *context, void *unused)
{
    uint64_t start = monotonic_ns();
    __real_rc_runtime_do_frame(runtime, handler, peek, context, unused);
    frame_ns += monotonic_ns() - start;
    ++frame_count;
}

int main(int argc, char **argv)
{
    assert(argc == 3 || argc == 4);
    const char *mode = argc == 4 ? argv[3] : "full";
    void *handle = core_load_library(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!handle) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    assert(strlen(argv[1]) < sizeof core_path);
    strcpy(core_path, argv[1]);
    BIND(init); BIND(deinit); BIND(get_system_info); BIND(get_system_av_info);
    BIND(reset); BIND(serialize_size); BIND(serialize); BIND(unserialize);
    BIND(load_game); BIND(unload_game); BIND(run); BIND(get_memory_data); BIND(get_memory_size);
    SET(environment, env); SET(video_refresh, video); SET(audio_sample, audio);
    SET(audio_sample_batch, batch); SET(input_poll, poll); SET(input_state, input);
    core_load();
    content = content_init(argv[2]);
    int heap_before = mallinfo().uordblks;
    assert(content && core_load_content(content) == 0);
    printf("whole-launch retained heap delta=%d bytes\n", mallinfo().uordblks - heap_before);
    printf("launch evaluator active=%d\n", ra_lab_active());
    advance(125);
    const uint32_t before_input = picture;
    const bool mapped_probe = !strcmp(mode, "mapped") || !strcmp(mode, "baseline");
    if (mapped_probe) assert(nonblank);
    size_t size = current_core.retro_serialize_size();
    void *before = malloc(size);
    assert(before && current_core.retro_serialize(before, size));
    if (!strcmp(mode, "empty")) goto complete;
    for (unsigned i = 0; i < 10; ++i) press(RETRO_DEVICE_ID_JOYPAD_A);
    if (mapped_probe) { assert(nonblank && picture != before_input); puts("PASS probe ready and action screens"); }
    if (ra_lab_notification()) {
        static uint16_t pixels[256 * 240];
        int popup_width = video_width <= 256 ? (int)video_width : 256;
        static unsigned char font[1024];
        memset(font, 0xff, sizeof font);
        bool audible = false;
        for (unsigned i = 0; i < 100; ++i) {
            int16_t left = 0, right = 0;
            ra_lab_mix(&left, &right, 48000);
            assert(left == right);
            audible |= left != 0;
        }
        struct timespec delay = {.tv_nsec = 250000000L};
        nanosleep(&delay, NULL);
        ra_lab_draw(pixels, popup_width, video_height <= 240 ? (int)video_height : 240, font);
        unsigned drawn = 0;
        for (unsigned i = 0; i < sizeof pixels / sizeof pixels[0]; ++i) drawn += pixels[i] != 0;
        assert(audible && drawn);
        printf("launch notification: %u overlay pixels, audible PCM\n", drawn);
    }
    if (!strcmp(mode, "mapped") || !strcmp(mode, "baseline")) {
        core_reset_game();
        assert(core_restore_state(before, size));
        advance(25);
        press(RETRO_DEVICE_ID_JOYPAD_A);
        goto complete;
    }
    if (!strcmp(mode, "partial")) goto complete;
    if (!strcmp(mode, "restore")) {
        core_reset_game();
        assert(core_restore_state(before, size));
        /* Same rewind branch as main: render the restored frame without evaluation. */
        core_render_rewind_frame();
        advance(25);
        for (unsigned i = 0; i < 10; ++i) press(RETRO_DEVICE_ID_JOYPAD_A);
    }
    press(RETRO_DEVICE_ID_JOYPAD_START);
    for (unsigned i = 0; i < 5; ++i) press(RETRO_DEVICE_ID_JOYPAD_UP);
    for (unsigned i = 0; i < 10; ++i) press(RETRO_DEVICE_ID_JOYPAD_A);
    press(RETRO_DEVICE_ID_JOYPAD_START);
    press(RETRO_DEVICE_ID_JOYPAD_DOWN);
    const unsigned char *ram = current_core.retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    assert(ram && ram[0x10] >= 20 && ram[0x11] >= 3);
    puts("launch gameplay advanced normally");
complete:
    printf("evaluation: %" PRIu64 " forward frames, %" PRIu64 " ns total\n", frame_count, frame_ns);
    free(before);
    core_unload_content();
    current_core.retro_deinit();
    core_close_library(handle);
}
