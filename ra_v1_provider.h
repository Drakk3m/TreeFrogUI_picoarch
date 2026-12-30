#ifndef RA_V1_PROVIDER_H
#define RA_V1_PROVIDER_H

#include <libretro.h>
#include <stdint.h>
#include <string.h>

enum ra_provider { RA_PROVIDER_NONE, RA_PROVIDER_FCEUMM, RA_PROVIDER_GAMBATTE, RA_PROVIDER_VBA_NEXT };

static inline enum ra_provider ra_provider_find(const char *name, const char *sha)
{
    static const struct {
        const char *name, *sha;
        enum ra_provider provider;
    } qualified[] = {
        {"fceumm_libretro.so", "c318c4217bf8c0396161e9a896289d85aa92219e5ef6abf44e89161c2e4954d8", RA_PROVIDER_FCEUMM},
        {"gambatte_libretro.so", "aa8c9a2d7bbfc7fc53715f93846fdf9760497f343d46620476dad659f4540aaa", RA_PROVIDER_GAMBATTE},
        {"vba_next_libretro.so", "6fc6f54c03a869c1ee30f511401f6c289011796a257e374551b2edd7130b5ea1", RA_PROVIDER_VBA_NEXT},
    };
    for (unsigned i = 0; i < sizeof qualified / sizeof qualified[0]; ++i)
        if (!strcmp(name, qualified[i].name) && (!sha || !strcmp(sha, qualified[i].sha)))
            return qualified[i].provider;
    return RA_PROVIDER_NONE;
}

struct ra_memory_region { uint32_t start, length; const uint8_t *data; };
struct ra_memory_view { struct ra_memory_region region[12]; unsigned count; };

static inline void ra_memory_add(struct ra_memory_view *view,
    uint32_t start, uint32_t length, const uint8_t *data)
{
    if (data && length && view->count < sizeof view->region / sizeof view->region[0])
        view->region[view->count++] = (struct ra_memory_region){start, length, data};
}

static inline const uint8_t *ra_memory_descriptor(const struct retro_memory_map *map,
    size_t start, size_t length, size_t offset, size_t select)
{
    for (unsigned i = 0; i < map->num_descriptors; ++i) {
        const struct retro_memory_descriptor *d = &map->descriptors[i];
        if (d->start == start && d->len >= length && d->offset == offset &&
                d->select == select && !d->disconnect && d->ptr)
            return (const uint8_t *)d->ptr + offset;
    }
    return NULL;
}

/* RA logical addresses for the exact qualified descriptors. Never treat
 * a nearby descriptor, a hole, or a larger logical window as backing RAM. */
static inline bool ra_memory_bind(struct ra_memory_view *view, enum ra_provider provider,
    unsigned console, const struct retro_memory_map *map, size_t system_size,
    const uint8_t *save, size_t save_size, bool mbc5)
{
    view->count = 0;
    if (provider == RA_PROVIDER_VBA_NEXT && console == 5) {
        const uint8_t *iwram = ra_memory_descriptor(map, 0x03000000, 0x8000, 0, 0);
        const uint8_t *ewram = ra_memory_descriptor(map, 0x02000000, 0x40000, 0, 0);
        const uint8_t *sram = ra_memory_descriptor(map, 0x0e000000, 0x10000, 0, 0);
        ra_memory_add(view, 0, 0x8000, iwram);
        ra_memory_add(view, 0x8000, 0x40000, ewram);
        if (sram == save && save_size >= 0x10000)
            ra_memory_add(view, 0x48000, 0x10000, sram);
        return iwram && ewram && system_size == 0x40000;
    }
    if (provider != RA_PROVIDER_GAMBATTE || (console != 4 && console != 6))
        return false;
    const uint8_t *bank0 = ra_memory_descriptor(map, 0xc000, 0x1000, 0, 0);
    const uint8_t *bank1 = ra_memory_descriptor(map, 0xd000, 0x1000, 0, 0);
    const uint8_t *hram = ra_memory_descriptor(map, 0xff80, 0x80, 0, 0);
    const uint8_t *high = console == 6
        ? ra_memory_descriptor(map, 0x10000, 0x6000, 0, 0xffffa000) : NULL;
    const uint8_t *io = ra_memory_descriptor(map, 0xff00, 0x80, 0x100, 0);
    ra_memory_add(view, 0xc000, 0x1000, bank0);
    ra_memory_add(view, 0xd000, 0x1000, bank1);
    ra_memory_add(view, 0xff80, 0x80, hram);
    ra_memory_add(view, 0xff00, 0x80, io);
    ra_memory_add(view, 0x10000, 0x6000, high);
    const uint8_t *sram = ra_memory_descriptor(map, 0xa000, 1, 0, 0xffffe000);
    if (save == sram && save_size) {
        ra_memory_add(view, 0xa000, save_size < 0x2000 ? save_size : 0x2000, save);
        /* Only MBC5 physical backing was qualified across bank changes. */
        if (mbc5 && save_size > 0x2000 && save_size <= 0x20000 && !(save_size % 0x2000))
            ra_memory_add(view, 0x16000, save_size - 0x2000, save + 0x2000);
    }
    return bank0 && bank1 && hram &&
        (console == 6 ? high && system_size == 0x8000 : system_size == 0x2000);
}

static inline bool ra_memory_read(void *context, uint32_t address, uint32_t width, uint32_t *value)
{
    const struct ra_memory_view *view = context;
    if (!width || width > 4 || address > UINT32_MAX - (width - 1)) return false;
    uint32_t result = 0;
    for (uint32_t byte = 0; byte < width; ++byte) {
        unsigned i = 0;
        const uint32_t at = address + byte;
        for (; i < view->count; ++i) {
            const struct ra_memory_region *r = &view->region[i];
            if (at >= r->start && at - r->start < r->length) {
                result |= (uint32_t)r->data[at - r->start] << (8 * byte);
                break;
            }
        }
        if (i == view->count) return false;
    }
    *value = result;
    return true;
}
#endif
