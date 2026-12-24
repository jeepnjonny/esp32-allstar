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

static int selftest(void)
{
    int bad = 0;
    char err[96];
    node_config_t *c = malloc(sizeof(*c)), *c2 = malloc(sizeof(*c2));
    config_defaults(c);
    config_defaults(c2);

    cJSON *j = cJSON_Parse("{\"cat_profile\":\"abcdefghijklmno\"}");
    err[0] = 0;
    bool ok = j && config_check_keys(j, err, sizeof(err)) && config_from_json(c, j, err, sizeof(err));
    printf("%s config: cat_profile 15 characters\n", ok ? "ok  " : "FAIL");
    bad += !ok;
    cJSON_Delete(j);

    j = cJSON_Parse("{\"cat_profile\":\"abcdefghijklmnop\"}");
    err[0] = 0;
    ok = j && config_from_json(c, j, err, sizeof(err));
    bool rejected = !ok && strstr(err, "cat_profile") != NULL;
    printf("%s config: cat_profile 16 characters rejected\n", rejected ? "ok  " : "FAIL");
    bad += !rejected;
    cJSON_Delete(j);

    j = cJSON_Parse("{\"cat_model\":0}");
    err[0] = 0;
    ok = config_check_keys(j, err, sizeof(err));
    rejected = !ok && strstr(err, "unknown setting") != NULL && strstr(err, "cat_model") != NULL;
    printf("%s config: old cat_model backup key rejected\n", rejected ? "ok  " : "FAIL");
    bad += !rejected;
    err[0] = 0;
    ok = j && config_from_json(c2, j, err, sizeof(err)) && c2->cat_profile[0] == 0;
    printf("%s config: old cat_model stored config loads as off\n", ok ? "ok  " : "FAIL");
    bad += !ok;
    cJSON_Delete(j);

    // A phone password's NVS key holds 15 characters at most. Short names keep the
    // old "ph_<user>" key (their stored passwords still work); long ones are hashed.
    char k1[PHONE_KEY_MAX], k2[PHONE_KEY_MAX], k3[PHONE_KEY_MAX];
    phone_secret_key("iaxrpt", k1);
    ok = strcmp(k1, "ph_iaxrpt") == 0;
    printf("%s phone key: short name keeps ph_<user>\n", ok ? "ok  " : "FAIL");
    bad += !ok;
    phone_secret_key("abcdefghijkl", k1);  // 12 characters: the longest that keeps the old key
    ok = strcmp(k1, "ph_abcdefghijkl") == 0 && strlen(k1) == 15;
    printf("%s phone key: 12 characters still ph_<user>\n", ok ? "ok  " : "FAIL");
    bad += !ok;
    phone_secret_key("kg7kmv-iaxrpt1", k1);
    phone_secret_key("kg7kmv-iaxrpt2", k2);
    phone_secret_key("kg7kmv-iaxrpt1", k3);
    ok = strlen(k1) <= 15 && strncmp(k1, "ph_", 3) != 0 && strcmp(k1, k2) != 0 && strcmp(k1, k3) == 0;
    printf("%s phone key: long names fit NVS, differ per name, stay stable\n", ok ? "ok  " : "FAIL");
    bad += !ok;

    free(c);
    free(c2);
    return bad;
}

int main(int argc, char **argv)
{
    int bad = selftest();
    int files_bad = 0;
    for (int i = 1; i < argc; i++) {
        char err[96] = "";
        bool ok = load(argv[i], err, sizeof(err));
        printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", argv[i], ok ? "" : ": ", err);
        files_bad += !ok;
    }
    printf("%d of %d files load\n", argc - 1 - files_bad, argc - 1);
    return (bad || files_bad) ? 1 : 0;
}
