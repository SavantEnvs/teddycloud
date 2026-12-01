/*
 * TAF (Toniebox audio file) on disk -> the content checks teddycloud runs on
 * every file in data/content and on uploads: isValidTaf() (4-byte header length
 * + protobuf TonieboxAudioFileHeader, SHA1/size validation), toniefile_is_valid()
 * (ogg page walk) and getTonieInfo() (header parse + the content JSON beside it).
 */
#include "tc_common.h"
#include "handler.h"
#include "toniefile.h"

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    tc_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const char *path = tc_write("data/content/500304E0", data, size);
    isValidTaf(path, true);
    toniefile_is_valid(path);
    tonie_info_t *info = getTonieInfo(path, false, get_settings());
    if (info)
        freeTonieInfo(info);
    remove(path);
    return 0;
}
