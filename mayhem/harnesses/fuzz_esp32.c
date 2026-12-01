/*
 * ESP32 firmware image (CLI --esp32-fixup / --esp32-extract, and
 * /api/esp32/uploadFirmware) -> src/esp32.c: app image segments +
 * checksum/SHA (esp32_fixup_image), partition table (esp32_fixup_partitions,
 * esp32_get_partition), wear-levelling + FatFs directory walk and file
 * extraction of the CERT folder (esp32_fat_extract_folder).
 *
 * The same calls esp32_fixup() and esp32_fat_extract() make, but on a handle
 * the harness opens and closes itself: esp32_fixup() never closes its handle
 * and esp32_fat_extract() leaks it when the "assets" partition is missing
 * (esp32.c:1614, esp32.c:1638), which would exhaust the fd table over a run.
 *
 * The input is a flash dump. Both CLI entry points reject a file smaller than
 * 0x9000 (esp32.c:1608, esp32.c:1627) because the partition table lives at
 * 0x9000; a shorter input is laid out as the start of a flash whose remaining
 * bytes are erased (0xFF), up to the end of the 0xC00-byte partition table, so
 * every input reaches the image and partition-table parsers.
 */
#include "tc_common.h"
#include "esp32.h"
#include "fs_ext.h"

#define ESP32_PART_TABLE 0x9000
#define ESP32_MIN_FLASH (ESP32_PART_TABLE + 0xC00)

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    tc_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char out[PATH_MAX];
    size_t len = size < ESP32_MIN_FLASH ? ESP32_MIN_FLASH : size;
    uint8_t *img = malloc(len);
    if (!img)
        abort();
    memset(img, 0xFF, len);
    if (size)
        memcpy(img, data, size);
    char *path = strdup(tc_write("work/fw.bin", img, len));
    free(img);
    snprintf(out, sizeof(out), "%s/work/extract", tc_base);
    mkdir(out, 0700);

    FsFile *file = fsOpenFileEx(path, "rb+");
    if (!file)
        abort();
    esp32_fixup_image(file, 0, len, true);
    esp32_fixup_partitions(file, ESP32_PART_TABLE, true);
    size_t part_offset = 0, part_size = 0;
    if (esp32_get_partition(file, ESP32_PART_TABLE, "assets", &part_offset, &part_size) == NO_ERROR)
        esp32_fat_extract_folder(file, part_offset, part_size, "CERT", out);
    fsCloseFile(file);

    free(path);
    tc_make_dirs();
    return 0;
}
