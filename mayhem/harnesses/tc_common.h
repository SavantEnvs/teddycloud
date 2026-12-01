/*
 * Shared setup for the teddycloud fuzz harnesses.
 *
 * Each process gets its own scratch base directory under $TMPDIR (the layout
 * teddycloud's settings_init() requires: config/, certs/*, data/*), settings
 * are initialised exactly like main() does for the CLI tools that need no
 * certificates (autogen_certs = false, so no RSA generation), the cloud and the
 * tonies.json auto-update stay off so nothing dials out.
 *
 * tc_reset() restores that state between inputs: the scratch tree is wiped and
 * re-created and settings are re-initialised from defaults, so files an input
 * uploads or settings it changes never leak into the next input.
 */
#ifndef TC_COMMON_H
#define TC_COMMON_H


#include <ftw.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "error.h"
#include "settings.h"
#include "mutex_manager.h"
#include "toniebox_state.h"
#include "cJSON.h"
#include "os_port.h"

static char tc_base[PATH_MAX];

static const char *tc_dirs[] = {
    "config", "certs", "certs/server", "certs/server_tb2", "certs/client",
    "data", "data/www", "data/www/web", "data/content", "data/library",
    "data/firmware", "data/cache", "work",
};

static int tc_rm_cb(const char *p, const struct stat *sb, int flag, struct FTW *ftw)
{
    (void)sb;
    (void)flag;
    if (ftw->level == 0)
        return 0;
    return remove(p);
}

static void tc_make_dirs(void)
{
    char p[PATH_MAX];
    nftw(tc_base, tc_rm_cb, 16, FTW_DEPTH | FTW_PHYS);
    for (size_t i = 0; i < sizeof(tc_dirs) / sizeof(tc_dirs[0]); i++)
    {
        snprintf(p, sizeof(p), "%s/%s", tc_base, tc_dirs[i]);
        mkdir(p, 0700);
    }
}

static void tc_settings(void)
{
    get_settings()->internal.autogen_certs = false;
    if (settings_init(tc_base, tc_base) != NO_ERROR)
    {
        fprintf(stderr, "settings_init failed for %s\n", tc_base);
        abort();
    }
    settings_set_unsigned("log.level", LOGLEVEL_OFF);
    settings_set_bool("cloud.enabled", false);
    settings_set_bool("core.tonies_json_auto_update", false);
}

static void tc_init(void)
{
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !*tmp)
        tmp = "/tmp";
    snprintf(tc_base, sizeof(tc_base), "%s/teddycloud-fuzz-XXXXXX", tmp);
    if (!mkdtemp(tc_base))
    {
        perror("mkdtemp");
        abort();
    }
    error_text_init();
    get_settings()->log.level = LOGLEVEL_OFF;
    tc_make_dirs();
    tc_settings();
    mutex_manager_init();
    toniebox_state_init();
    cJSON_Hooks hooks = {.malloc_fn = osAllocMem, .free_fn = osFreeMem};
    cJSON_InitHooks(&hooks);
}

static void tc_reset(void)
{
    tc_make_dirs();
    /* settings_deinit() frees everything, including the strings settings_init() parks for
       its grace period, so re-initialising per input does not grow without bound */
    settings_deinit();
    tc_settings();
}

/* write the input to <base>/<rel>; returns the absolute path (static buffer) */
static const char *tc_write(const char *rel, const uint8_t *data, size_t size)
{
    static char p[PATH_MAX];
    snprintf(p, sizeof(p), "%s/%s", tc_base, rel);
    FILE *f = fopen(p, "wb");
    if (!f)
    {
        perror(p);
        abort();
    }
    if (size && fwrite(data, 1, size, f) != size)
        abort();
    fclose(f);
    return p;
}

#endif
