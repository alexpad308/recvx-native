#include "versions/ps2/content/sound_timer.h"
#include "versions/ps2/content/baseline.h"
#include <stdlib.h>
#include <string.h>

static uint32_t u32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int container_valid(const unsigned char *image, size_t size)
{
    /* This image's ROMDIR starts at zero; file extents are aligned to16.
     * The final file need not carry its alignment padding in the image. */
    const uint32_t directory_size = u32(image + 28);
    size_t offset = 0;
    if (directory_size < 48 || directory_size % 16 || directory_size > size)
        return 0;
    for (size_t p = 0; p < directory_size; p += 16) {
        const unsigned char *record = image + p;
        if (!record[0]) return p + 16 == directory_size;
        if (!memchr(record, 0, 10)) return 0;
        const uint32_t length = u32(record + 12);
        if (offset > size || length > size - offset) return 0;
        offset += ((size_t)length + 15) & ~(size_t)15;
    }
    return 0;
}

static int elf_valid(const unsigned char *driver, size_t size)
{
    const uint32_t offset = u32(driver + 28);
    const unsigned stride = driver[42] | (unsigned)driver[43] << 8;
    const unsigned count = driver[44] | (unsigned)driver[45] << 8;
    if (stride != 32 || !count || offset > size || count > (size - offset) / stride)
        return 0;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char *p = driver + offset + i * stride;
        const uint32_t start = u32(p + 4), length = u32(p + 16);
        if (start > size || length > size - start) return 0;
    }
    const uint32_t sections = u32(driver + 32);
    const unsigned section_stride = driver[46] | (unsigned)driver[47] << 8;
    const unsigned section_count = driver[48] | (unsigned)driver[49] << 8;
    if (section_count && (section_stride != 40 || sections > size ||
        section_count > (size - sections) / section_stride)) return 0;
    for (unsigned i = 0; i < section_count; ++i) {
        const unsigned char *p = driver + sections + i * section_stride;
        if (u32(p + 4) == 8) continue; /* SHT_NOBITS */
        const uint32_t start = u32(p + 16), length = u32(p + 20);
        if (start > size || length > size - start) return 0;
    }
    return 1;
}

/* Local ISO evidence and bounded original-instruction comparison:
 * tools/project/checks/check_sound_timer.py, reports/SOUND_TIMER_2026_09_28.md.
 * TIMEMANI exports timrman1.2. Alloc(1,32,1) permits counters3..5;
 * Setup(id,1,0,1) selects IOP clock /1; handler/start produce mode0x58,
 * target153600. Availability changes the counter, never this rate.
 * Fingerprints contain no proprietary payload. */
int recvx_sound_timer_profile(const void *image, size_t image_size,
    const void *driver, size_t driver_size, RecvxSoundClock *output)
{
    char image_hash[65], driver_hash[65];
    if (!image || !driver || !output || image_size < 176 || driver_size < 52 ||
        image_size > 1024u * 1024u || driver_size > 1024u * 1024u)
        return RECVX_SOUND_CLOCK_INVALID;
    if (memcmp(image, "RESET\0\0\0\0\0", 10) ||
        memcmp((const unsigned char *)image + 16, "ROMDIR\0\0\0\0", 10) ||
        memcmp(driver, "\x7f" "ELF\x01\x01\x01", 7))
        return RECVX_SOUND_CLOCK_INVALID;
    if (!container_valid(image, image_size) || !elf_valid(driver, driver_size))
        return RECVX_SOUND_CLOCK_INVALID;
    if (!recvx_sha256_bytes(image, image_size, image_hash) ||
        !recvx_sha256_bytes(driver, driver_size, driver_hash))
        return RECVX_SOUND_CLOCK_REQUIRED;
    if (strcmp(image_hash, "70feddff98332f921a66694e7e96bee1b3621ae26fce20c1bc1c8b4aeceb14c6") ||
        strcmp(driver_hash, "1d2413b011981c4e5d8bc10c0619abc26cba0530896db95fed999c38a3af6d30"))
        return RECVX_SOUND_CLOCK_REQUIRED;
    RecvxSoundClock staged = {0};
    recvx_sound_clock_init(&staged);
    *output = staged;
    return RECVX_SOUND_CLOCK_OK;
}

int recvx_sound_timer_load(RecvxDisc *disc, RecvxSoundClock *output)
{
    RecvxRange image, driver;
    if (!disc || !output) return RECVX_SOUND_CLOCK_INVALID;
    if (!recvx_disc_find(disc, "PS2_DATA/MODULES/IOPRP213.IMG", &image) ||
        !recvx_disc_find(disc, "PS2_DATA/MODULES/TSNDDRV.IRX", &driver))
        return RECVX_SOUND_CLOCK_REQUIRED;
    if (image.size < 176 || driver.size < 52 ||
        image.size > 1024u * 1024u || driver.size > 1024u * 1024u)
        return RECVX_SOUND_CLOCK_INVALID;
    unsigned char *image_bytes = malloc((size_t)image.size);
    unsigned char *driver_bytes = malloc((size_t)driver.size);
    int result = RECVX_SOUND_CLOCK_REQUIRED;
    if (image_bytes && driver_bytes &&
        recvx_disc_read(disc, image, 0, image_bytes, (size_t)image.size) &&
        recvx_disc_read(disc, driver, 0, driver_bytes, (size_t)driver.size))
        result = recvx_sound_timer_profile(image_bytes, (size_t)image.size,
                                           driver_bytes, (size_t)driver.size, output);
    free(image_bytes);
    free(driver_bytes);
    return result;
}
