/*
 * Content JSON beside a TAF (data/content/<ruid>.json, written by the web API
 * and by users) -> load_content_json(): parse, version migration, field
 * extraction; then save_content_json() round-trips it.
 */
#include "tc_common.h"
#include "contentJson.h"

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    tc_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char content[PATH_MAX];
    tc_write("data/content/00000001.json", data, size);
    snprintf(content, sizeof(content), "%s/data/content/00000001", tc_base);
    contentJson_t cj;
    memset(&cj, 0, sizeof(cj));
    if (load_content_json(content, &cj, false, get_settings()) == NO_ERROR)
    {
        snprintf(content, sizeof(content), "%s/data/content/00000002", tc_base);
        save_content_json(content, &cj);
    }
    free_content_json(&cj);
    tc_make_dirs();
    return 0;
}
