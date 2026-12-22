#ifndef RA_V1_VIEW_H
#define RA_V1_VIEW_H
#include "ra_v1_limits.h"
#include <stdbool.h>
#include <stddef.h>
struct ra_v1_view_item {
    const char *id, *title, *description, *badge;
    unsigned points;
    bool unlocked;
};
struct ra_v1_view {
    unsigned count, unlocked;
    bool diagnostic, known;
    char profile[257];
    struct ra_v1_view_item items[RA_V1_ACHIEVEMENTS];
    void *owner;
};
bool ra_v1_view_open(const char *root, const char *absolute_rom, struct ra_v1_view *view);
void ra_v1_view_close(struct ra_v1_view *view);
bool ra_v1_view_profile(const char *root, char display[257], char *avatar, size_t capacity);
bool ra_v1_view_player_id(const char *root, char selected[37]);
int ra_v1_view_total(const char *root, bool diagnostic);
#endif
