#include <assert.h>
#include <stdio.h>
#include "ra_v1_view.h"
int main(int argc, char **argv)
{
    assert(argc == 5);
    for (int i = 2; i < argc; ++i) {
        struct ra_v1_view view;
        assert(ra_v1_view_open(argv[1], argv[i], &view));
        assert(view.count == 1 && view.unlocked == 1 && view.diagnostic && view.items[0].badge);
        ra_v1_view_close(&view);
    }
    assert(ra_v1_view_total(argv[1], true) == 3);
    assert(ra_v1_view_total(argv[1], false) == -1);
    puts("PASS three frontend galleries, badges, Home diagnostic count and official separation");
}
