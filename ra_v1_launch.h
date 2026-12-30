#ifndef RA_V1_LAUNCH_H
#define RA_V1_LAUNCH_H
#include <stdbool.h>
#include <stddef.h>
struct ra_v1_package;
struct ra_v1_package *ra_v1_package_open(const char *root, const char *rom, const char *sha256);
struct ra_v1_package *ra_v1_package_open_for_console(const char *root, const char *rom,
    const char *sha256, unsigned console);
bool ra_v1_package_activate(struct ra_v1_package *package, const char *core_sha256, size_t ram_size);
void ra_v1_package_free(struct ra_v1_package *package);
#endif
