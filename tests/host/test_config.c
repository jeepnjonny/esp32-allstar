// SPDX-License-Identifier: GPL-3.0-or-later
// Loads JSON files the way the web page's "Apply restore" does (POST
// /api/config): config_check_keys, then config_from_json onto the
// defaults, then a round trip through config_to_json. Run on the preset
// files in configs/presets so a renamed or removed setting breaks the build
// instead of a user's import.
#include "config.h"
#include "node_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

node_state_t g_state;
uint32_t now_ms(void) { return 0; }

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *b = malloc(n + 1);
    if (b && fread(b, 1, n, f) != (size_t)n) { free(b); b = NULL; }
    if (b) b[n] = 0;
    fclose(f);
    return b;
}

static bool load(const char *path, char *err, int el)
{
    char *s = slurp(path);
    cJSON *j = s ? cJSON_Parse(s) : NULL;
    free(s);
    if (!j) { snprintf(err, el, "not JSON"); return false; }
    cJSON_DeleteItemFromObject(j, "version");             // the page drops it
    bool ok = config_check_keys(j, err, el);
    cJSON *sched = cJSON_DetachItemFromObject(j, "sched"); // web.c checks it on its own
    if (ok && sched && !cJSON_IsArray(sched)) { snprintf(err, el, "sched must be a list"); ok = false; }
    node_config_t *c = malloc(sizeof(*c)), *c2 = malloc(sizeof(*c2));
    config_defaults(c);
    config_defaults(c2);
    if (ok) ok = config_from_json(c, j, err, el);
    if (ok) {      // what the node stores must load again
        cJSON *o = config_to_json(c);
        ok = config_from_json(c2, o, err, el);
        cJSON_Delete(o);
    }
    free(c); free(c2);
    cJSON_Delete(sched);
    cJSON_Delete(j);
    return ok;
}

int main(int argc, char **argv)
{
    int bad = 0;
    for (int i = 1; i < argc; i++) {
        char err[96] = "";
        bool ok = load(argv[i], err, sizeof(err));
        printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", argv[i], ok ? "" : ": ", err);
        bad += !ok;
    }
    printf("%d of %d files load\n", argc - 1 - bad, argc - 1);
    return bad ? 1 : 0;
}
