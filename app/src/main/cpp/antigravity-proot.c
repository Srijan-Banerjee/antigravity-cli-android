/*
 * Minimal preload shim used only for the proot launcher wrapper.
 *
 * proot must be started with LD_LIBRARY_PATH pointing at the app private
 * prefix so the dynamic linker can find bionic libc/libtalloc when the
 * hardcoded /data/data/com.termux RUNPATH does not exist. proot however
 * passes its own environment through to the guest, and a bionic library
 * path inside a glibc container breaks every guest binary.
 *
 * The wrapper sets ANTIGRAVITY_PROOT_STRIP_ENV to the comma separated
 * list of variables to remove. This constructor runs after the linker
 * has resolved and loaded proot (and this library), before proot's main
 * executes, so the environment handed to the guest is clean.
 */

#include <stdlib.h>
#include <string.h>

__attribute__((constructor))
static void antigravity_proot_strip_env(void) {
    const char *vars = getenv("ANTIGRAVITY_PROOT_STRIP_ENV");
    if (vars == NULL || vars[0] == '\0') return;

    char *copy = strdup(vars);
    if (copy == NULL) return;

    char *save = NULL;
    for (char *token = strtok_r(copy, ",", &save); token != NULL;
         token = strtok_r(NULL, ",", &save)) {
        while (*token == ' ' || *token == '\t') token++;
        char *end = token + strlen(token);
        while (end > token && (end[-1] == ' ' || end[-1] == '\t')) end--;
        *end = '\0';
        if (*token != '\0') unsetenv(token);
    }

    free(copy);
    unsetenv("ANTIGRAVITY_PROOT_STRIP_ENV");
}
