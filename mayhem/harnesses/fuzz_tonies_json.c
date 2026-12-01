/*
 * tonies.json / tonies.custom.json (downloaded from the cloud or edited by the
 * user) -> tonies_readJson(): cJSON parse of the v1 schema and the lookup cache
 * built from it, then the lookups the server runs against that cache.
 */
#include "tc_common.h"
#include "toniesJson.h"

/* defined in src/toniesJson.c, not exported by its header */
void tonies_deinit_base(toniesJson_item_t *toniesCache, size_t *toniesCount);

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    tc_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *path = strdup(tc_write("work/tonies.json", data, size));
    toniesJson_item_t *cache = NULL;
    size_t count = 0;
    tonies_readJson(path, &cache, &count);
    tonies_deinit_base(cache, &count);
    free(path);
    return 0;
}
