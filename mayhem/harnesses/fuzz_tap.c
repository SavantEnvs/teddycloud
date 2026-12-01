/*
 * TAP playlist JSON (data/library/*.tap, uploaded through the web UI) ->
 * tap_load(): cJSON parse, field extraction and path resolution.
 */
#include "tc_common.h"
#include "tonie_audio_playlist.h"

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    tc_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *path = strdup(tc_write("data/library/x.tap", data, size));
    tonie_audio_playlist_t tap;
    memset(&tap, 0, sizeof(tap));
    tap_load(path, &tap);
    tap_free(&tap);
    free(path);
    return 0;
}
