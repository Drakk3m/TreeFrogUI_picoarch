#include "ra_v1_nes.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define ALL (RA_V1_BYTE | RA_V1_DELTA | RA_V1_MEASURED | RA_V1_RESET_IF | RA_V1_HITCOUNT)
#define SIZE(s, features) ra_v1_nes_trigger_size(s, sizeof(s) - 1, features)

int main(int argc, char **argv)
{
    const char *approved = "c318c4217bf8c0396161e9a896289d85aa92219e5ef6abf44e89161c2e4954d8";
    assert(ra_v1_nes_provider(approved, 7, 2048));
    assert(!ra_v1_nes_provider(approved, 7, 2049));
    assert(!ra_v1_nes_provider(approved, 3, 2048));
    assert(!ra_v1_nes_provider("other-core", 7, 2048));
    assert(!ra_v1_nes_provider(NULL, 7, 2048));
    assert(SIZE("0xH07ff=255", ALL) > 0);
    assert(!SIZE("0xH0800=255", ALL));
    assert(!SIZE("0xH0=d0xHffffffff", ALL));
    assert(!SIZE("0xH0=256", ALL));
    assert(!SIZE("0xH0=1_", ALL));
    assert(!SIZE("0xH000000000=1", ALL));
    assert(!SIZE("I:0xH0=1_0xH1=1", ALL));
    assert(!SIZE("0xH0=1S0xH1=1", ALL));
    assert(!SIZE("0xH0=1.0.", ALL));
    assert(!SIZE("0xH0=1.10000.", ALL));
    assert(!SIZE("0xH0=1\0tail", ALL));
    assert(!SIZE("0xH0=1\n", ALL));
    assert(!SIZE("d0xH0=1", RA_V1_BYTE));
    assert(!SIZE("M:0xH0=1", RA_V1_BYTE));
    assert(!SIZE("R:0xH0=1", RA_V1_BYTE));
    assert(!SIZE("0xH0=1.2.", RA_V1_BYTE));
    assert(!SIZE("0xH0=1", ALL | (1u << 6)));

    char terms[1025] = "0xH0=1";
    for (unsigned i = 1; i < 32; ++i) strcat(terms, "_0xH0=1");
    assert(ra_v1_nes_trigger_size(terms, strlen(terms), ALL));
    strcat(terms, "_0xH0=1");
    assert(!ra_v1_nes_trigger_size(terms, strlen(terms), ALL));

    size_t total = 0;
    for (int i = 1; i < argc; ++i) {
        size_t bytes = ra_v1_nes_trigger_size(argv[i], strlen(argv[i]), ALL);
        assert(bytes);
        total += bytes;
    }
    assert(total <= RA_V1_NES_SET_BUDGET);
    printf("PASS provider and syntax checks, %d laboratory triggers, %zu rcheevos bytes\n",
           argc - 1, total);
    return 0;
}
