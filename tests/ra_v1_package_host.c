#include "ra_v1_launch.h"
#include "ra_v1_snapshot.h"
#include <assert.h>
#include <stdbool.h>
#include <string.h>

int main(int argc, char **argv)
{
    assert(argc == 4);
    struct ra_v1_snapshot rom;
    assert(ra_v1_snapshot_open(argv[2], &rom));
    struct ra_v1_package *package = ra_v1_package_open(argv[1], argv[2], rom.sha256);
    assert((package != NULL) == (strcmp(argv[3], "accept") == 0));
    ra_v1_package_free(package);
    ra_v1_snapshot_close(&rom);
    return 0;
}
