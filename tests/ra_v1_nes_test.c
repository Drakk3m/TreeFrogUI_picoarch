#include "ra_lab.h"
#include "ra_v1_nes.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define SIZE(s) ra_v1_nes_trigger_size(s, sizeof(s) - 1, RA_V1_NES_SET_BUDGET)
static const char approved[] = "c318c4217bf8c0396161e9a896289d85aa92219e5ef6abf44e89161c2e4954d8";

static bool capture(void *context, const char *id)
{
    unsigned *events = context;
    assert(!strcmp(id, "2"));
    ++*events;
    return true;
}

static void test_invalid_frame(void)
{
    /* Trigger 2 can fire during the same frame as trigger 1's invalid
     * indirect read. Its hit counter must never leak into a later launch. */
    struct ra_v1_trigger triggers[] = {
        {.id = "1", .title = "Indirect", .condition = "I:0x0010_0xH0000=7"},
        {.id = "2", .title = "Hits", .condition = "0xH0020=1.2."},
    };
    uint8_t ram[RA_V1_NES_RAM_SIZE] = {0};
    unsigned events = 0;
    assert(ra_lab_open_v1(approved, sizeof ram, triggers, 2, capture, &events));
    for (unsigned i = 0; i < 10; ++i) ra_lab_tick(ram, sizeof ram);
    ram[0x20] = 1;
    ra_lab_tick(ram, sizeof ram);
    ram[0x11] = 8;
    ra_lab_tick(ram, sizeof ram);
    assert(!ra_lab_active() && !events && !ra_lab_notification());
    ram[0x11] = 0;
    ra_lab_tick(ram, sizeof ram);
    assert(!events);

    ram[0x20] = 0;
    assert(ra_lab_open_v1(approved, sizeof ram, triggers, 2, capture, &events));
    for (unsigned i = 0; i < 10; ++i) ra_lab_tick(ram, sizeof ram);
    ram[0x20] = 1;
    ra_lab_tick(ram, sizeof ram);
    assert(!events);
    ra_lab_tick(ram, sizeof ram);
    assert(events == 1);
    ra_lab_close();
}

int main(int argc, char **argv)
{
    assert(ra_v1_nes_provider(approved, 7, 2048));
    assert(!ra_v1_nes_provider(approved, 7, 2049));
    assert(!ra_v1_nes_provider(approved, 3, 2048));
    assert(!ra_v1_nes_provider("other-core", 7, 2048));
    assert(!ra_v1_nes_provider(NULL, 7, 2048));
    assert(SIZE("0xH07ff=255"));
    assert(SIZE("I:0x0010_0xH0000=7"));
    assert(SIZE("0xH0010=1S0xM0011=1"));
    assert(SIZE("P:0xH0010=0_0x0012=h1234"));
    assert(SIZE("0xX07fc=1"));
    assert(SIZE("0x 0012=h1234"));
    assert(SIZE("p0xH0010=1"));
    assert(SIZE("2=2.60."));
    assert(SIZE("2=2.10000.") > 0);
    assert(SIZE("R:0xH0000=1_0xH0001=1") > 0);
    assert(ra_v1_nes_trigger_size("2=2.60.", 7, 1) == RA_V1_TRIGGER_BUDGET);
    assert(0 > SIZE("0xH0=1::0xH1=1"));
    assert(0 > SIZE("0xH0=1_"));
    assert(0 > SIZE("0xH0=1\0tail"));
    assert(0 > SIZE("0xH0=1\n"));

    char long_trigger[RA_V1_CONDITION_BYTES + 1] = "0xH0000=1";
    size_t used = strlen(long_trigger);
    for (unsigned i = 1; i < 48; ++i) {
        int added = snprintf(long_trigger + used, sizeof long_trigger - used,
            "_0xH%04x=1", i);
        assert(added > 0 && (size_t)added < sizeof long_trigger - used);
        used += (size_t)added;
    }
    assert(ra_v1_nes_trigger_size(long_trigger, used, RA_V1_NES_SET_BUDGET) > 0);

    uint8_t ram[RA_V1_NES_RAM_SIZE] = {[2044] = 1, [2045] = 2, [2046] = 3, [2047] = 4};
    uint32_t value = 0;
    assert(ra_v1_nes_read(ram, sizeof ram, 2044, 4, &value) && value == 0x04030201);
    assert(!ra_v1_nes_read(ram, sizeof ram, 2045, 4, &value));
    assert(!ra_v1_nes_read(ram, sizeof ram, UINT32_MAX, 1, &value));
    assert(!ra_v1_nes_read(ram, sizeof ram, 0, 0, &value));
    test_invalid_frame();
    size_t total = 0;
    for (int i = 1; i < argc; ++i) {
        int bytes = ra_v1_nes_trigger_size(argv[i], strlen(argv[i]), RA_V1_NES_SET_BUDGET - total);
        assert(bytes > 0);
        total += bytes;
    }
    assert(total <= RA_V1_NES_SET_BUDGET);
    printf("PASS native preflight, fault isolation and %d laboratory triggers (%zu bytes)\n",
           argc - 1, total);
    return 0;
}
