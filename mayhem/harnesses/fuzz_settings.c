/*
 * Settings files (config/config.overlay.ini, user-editable and written by the
 * web UI) -> settings_load() -> settings_load_ovl(): line splitting, overlay
 * "overlay.<boxid>." prefixes, settings_sanitize_box_id, per-type value
 * parsing and range checks for every option in the option map.
 *
 * settings_init() is the real entry point: it resets every option to its
 * default and calls settings_load(), which parses config.ini (absent here, so
 * written from defaults) and then the overlay file holding the input. The
 * overlay parser handles plain "<option>=<value>" lines too, so this covers
 * both file forms. settings_deinit() first frees the previous input's state.
 */
#include "tc_common.h"

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    tc_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    tc_make_dirs();
    tc_write("config/config.overlay.ini", data, size);
    settings_deinit();
    tc_settings();
    return 0;
}
