// SPDX-License-Identifier: GPL-3.0-or-later
#include "voice.h"
#include "voice_phrase.h"
#include "radio_profiles.h"
#include "repeater.h"
#include "ulaw.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <dirent.h>
#include <sys/stat.h>
#include "esp_log.h"
#include "esp_spiffs.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "voice";

#define BASE          "/v"
#define PACK_PATH     BASE "/words.pak"
#define PACK_NEW      BASE "/words.new"
#define ID_PATH       BASE "/id.ul"
#define NAME_DIR      "n/"  // node names: /v/n/<node>.ul (SPIFFS has no real folders)
#define NAME_LEN      28
#define PACK_MAX      (4 * 1024 * 1024)
#define CLIP_MAX      (VOICE_MAX_S * 8000)
#define NAME_CLIP_MAX (10 * 8000)
#define MSG_COUNT     8  // custom messages for the scheduler: /v/msg1.ul ... /v/msg8.ul
#define MSG_PATH      BASE "/msg%d.ul"

typedef struct {
    char name[NAME_LEN];
    uint32_t off, len;
} entry_t;

static SemaphoreHandle_t s_lock;  // the file system, pack and name list
static volatile bool s_mounted, s_formatting;
static FILE *s_pack;      // only used when the pack could not be loaded to PSRAM
static uint8_t *s_pack_ram;  // the whole pack in PSRAM: a SPIFFS seek per word is far too slow
static entry_t *s_idx;  // PSRAM, sorted by name
static int s_count;
static uint32_t s_pack_bytes, s_pack_audio;
static char s_names[VOICE_MAX_NAMES][12];
static int s_nnames;

static uint8_t *s_id;  // voice ID recording (PSRAM)
static int s_id_len, s_id_users;
static portMUX_TYPE s_id_mux = portMUX_INITIALIZER_UNLOCKED;

typedef struct {
    char *phrase;
    bool air;
} job_t;
static QueueHandle_t s_q;

static void *ps_malloc(size_t n)
{
    return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT);
}

// ---- word pack ----

static void pack_close(void)
{
    if (s_pack)
        fclose(s_pack);
    s_pack = NULL;
    free(s_pack_ram);
    s_pack_ram = NULL;
    free(s_idx);
    s_idx = NULL;
    s_count = 0;
    s_pack_bytes = s_pack_audio = 0;
}

static int cmp_entry(const void *a, const void *b)
{
    return strncmp(((const entry_t *)a)->name, ((const entry_t *)b)->name, NAME_LEN);
}

// Checks and loads a pack's index. Returns false (and closes it) if it isn't one.
static bool pack_open(const char *path, char *err, int cap)
{
    pack_close();
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, cap, "no word pack");
        return false;
    }
    struct stat st;
    uint8_t h[12];
    uint32_t ver, count;
    if (stat(path, &st) != 0 || fread(h, 1, 12, f) != 12 || memcmp(h, "ASLW", 4) != 0) {
        snprintf(err, cap, "not a word pack (build it with tools/voice/build_word_pack.py)");
        goto bad;
    }
    memcpy(&ver, h + 4, 4);
    memcpy(&count, h + 8, 4);
    if (ver != 1 || count == 0 || count > 4096) {
        snprintf(err, cap, "unsupported word pack (version %u)", (unsigned)ver);
        goto bad;
    }
    entry_t *idx = ps_malloc(count * sizeof(entry_t));
    if (!idx) {
        snprintf(err, cap, "out of memory");
        goto bad;
    }
    if (fread(idx, sizeof(entry_t), count, f) != count) {
        free(idx);
        snprintf(err, cap, "word pack is cut short");
        goto bad;
    }
    uint32_t audio = 0;
    for (uint32_t i = 0; i < count; i++) {
        idx[i].name[NAME_LEN - 1] = 0;
        if (idx[i].off > st.st_size || idx[i].len > st.st_size - idx[i].off) {
            free(idx);
            snprintf(err, cap, "word pack is damaged");
            goto bad;
        }
        if (idx[i].name[0] != '_')
            audio += idx[i].len;
    }
    qsort(idx, count, sizeof(entry_t), cmp_entry);  // the builder sorts too; be sure
    // Read the pack into PSRAM once. SPIFFS lseek walks the file's index pages with
    // the flash cache off, so a seek per word stalled both CPUs for seconds and the
    // task watchdog reset the node when 8 links queued 8 announcements back to back.
    s_pack_ram = heap_caps_malloc(st.st_size, MALLOC_CAP_SPIRAM);  // never internal RAM
    if (s_pack_ram) {
        if (fseek(f, 0, SEEK_SET) != 0 || fread(s_pack_ram, 1, st.st_size, f) != (size_t)st.st_size) {
            ESP_LOGW(TAG, "word pack read failed: using it from flash");
            free(s_pack_ram);
            s_pack_ram = NULL;
        } else {
            fclose(f);
            f = NULL;
        }
    }
    s_pack = f;
    s_idx = idx;
    s_count = count;
    s_pack_bytes = st.st_size;
    s_pack_audio = audio;
    return true;
bad:
    fclose(f);
    return false;
}

static const entry_t *pack_find(const char *name)
{
    if (!s_idx)
        return NULL;
    entry_t key;
    strlcpy(key.name, name, sizeof(key.name));
    return bsearch(&key, s_idx, s_count, sizeof(entry_t), cmp_entry);
}

// ---- node names ----

static void names_scan(void)
{
    s_nnames = 0;
    DIR *d = opendir(BASE);
    if (!d)
        return;
    struct dirent *e;
    while ((e = readdir(d)) && s_nnames < VOICE_MAX_NAMES) {
        const char *n = e->d_name;
        if (strncmp(n, NAME_DIR, 2) != 0)
            continue;
        const char *dot = strstr(n, ".ul");
        int len = dot ? dot - (n + 2) : 0;
        if (len <= 0 || len >= (int)sizeof(s_names[0]))
            continue;
        memcpy(s_names[s_nnames], n + 2, len);
        s_names[s_nnames][len] = 0;
        s_nnames++;
    }
    closedir(d);
}

static bool has_name(const char *node)
{
    for (int i = 0; i < s_nnames; i++)
        if (strcmp(s_names[i], node) == 0)
            return true;
    return false;
}

// ---- voice ID ----

static void id_set(uint8_t *p, int len)
{
    uint8_t *old;
    for (;;) {  // wait until no ID is playing (at most one recording long)
        taskENTER_CRITICAL(&s_id_mux);
        if (s_id_users == 0) {
            old = s_id;
            s_id = p;
            s_id_len = len;
            taskEXIT_CRITICAL(&s_id_mux);
            break;
        }
        taskEXIT_CRITICAL(&s_id_mux);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    free(old);
}

static void id_load(void)
{
    uint8_t *p = NULL;
    int len = 0;
    FILE *f = fopen(ID_PATH, "rb");
    if (f) {
        struct stat st;
        if (stat(ID_PATH, &st) == 0 && st.st_size > 0 && st.st_size <= CLIP_MAX && (p = ps_malloc(st.st_size))) {
            len = fread(p, 1, st.st_size, f);
            if (len != st.st_size) {
                free(p);
                p = NULL;
                len = 0;
            }
        }
        fclose(f);
    }
    id_set(p, len);
}

bool voice_id_get(const uint8_t **p, int *len)
{
    bool ok;
    taskENTER_CRITICAL(&s_id_mux);
    ok = s_id && s_id_len > 0;
    if (ok) {
        *p = s_id;
        *len = s_id_len;
        s_id_users++;
    }
    taskEXIT_CRITICAL(&s_id_mux);
    return ok;
}

void voice_id_put(void)
{
    taskENTER_CRITICAL(&s_id_mux);
    if (s_id_users > 0)
        s_id_users--;
    taskEXIT_CRITICAL(&s_id_mux);
}

// ---- rendering ----

typedef struct {
    uint8_t *buf;
    int len, cap;
    int missing;
} rbuf_t;

static void put_file(rbuf_t *r, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        r->missing++;
        return;
    }
    int n = fread(r->buf + r->len, 1, r->cap - r->len, f);
    if (n > 0)
        r->len += n;
    fclose(f);
}

static void emit(void *ctx, const char *w)
{
    rbuf_t *r = ctx;
    if (r->len >= r->cap)
        return;
    vTaskDelay(1);                      // each word scans SPIFFS (slow): let the idle task run, or the watchdog trips
    if (w[0] == '~') {                  // tone or silence: ~f,ms[,amplitude out of 32768]
        int f = 0, ms = 0, amp = 2048;  // app_rpt's telemetry tone level
        sscanf(w + 1, "%d,%d,%d", &f, &ms, &amp);
        int n = ms * 8;
        if (n > r->cap - r->len)
            n = r->cap - r->len;
        for (int i = 0; i < n; i++)
            r->buf[r->len++] = ulaw_encode(f > 0 ? (int16_t)(amp * sinf(2 * (float)M_PI * f * i / 8000)) : 0);
        return;
    }
    if (strcmp(w, "custom/id") == 0) {
        put_file(r, ID_PATH);
        return;
    }
    if (strncmp(w, "custom/msg", 10) == 0 && w[10] >= '1' && w[10] < '1' + MSG_COUNT && !w[11]) {
        char path[24];
        snprintf(path, sizeof(path), MSG_PATH, w[10] - '0');
        put_file(r, path);
        return;
    }
    if (strncmp(w, "nodenames/", 10) == 0) {
        char path[48];
        snprintf(path, sizeof(path), BASE "/" NAME_DIR "%s.ul", w + 10);
        put_file(r, path);
        return;
    }
    const entry_t *e = pack_find(w);
    if (!e || !s_pack) {
        r->missing++;
        ESP_LOGD(TAG, "no word %s", w);
        return;
    }
    uint32_t n = e->len;
    if (n > (uint32_t)(r->cap - r->len))
        n = r->cap - r->len;
    if (s_pack_ram) {
        memcpy(r->buf + r->len, s_pack_ram + e->off, n);
        r->len += n;
    } else if (s_pack && fseek(s_pack, e->off, SEEK_SET) == 0) {
        r->len += fread(r->buf + r->len, 1, n, s_pack);
    }
}

static void render(const job_t *j)
{
    rbuf_t r = { .cap = CLIP_MAX };
    r.buf = heap_caps_malloc(r.cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!r.buf) {
        ESP_LOGW(TAG, "out of memory");
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    vp_expand(j->phrase, has_name, emit, &r);
    xSemaphoreGive(s_lock);
    if (r.missing)
        ESP_LOGW(TAG, "\"%s\": %d words not in the word pack", j->phrase, r.missing);
    if (r.len <= 0) {
        free(r.buf);
        return;
    }
    uint8_t *b = heap_caps_realloc(r.buf, r.len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (b)
        r.buf = b;
    ESP_LOGI(TAG, "%s: \"%s\" (%.1f s)", j->air ? "say" : "preview", j->phrase, r.len / 8000.0f);
    if (j->air)
        repeater_send_voice(r.buf, r.len, true);
    else
        repeater_preview_voice(r.buf, r.len);
}

bool voice_ready(void)
{
    return s_mounted && s_count > 0;
}

bool voice_say(const char *phrase, bool air)
{
    // the panel speaker test can play recordings without a word pack
    if (!(air ? voice_ready() : s_mounted) || !s_q || !phrase || !phrase[0])
        return false;
    job_t j = { .air = air };
    size_t n = strlen(phrase) + 1;
    if (!(j.phrase = ps_malloc(n)))
        return false;
    memcpy(j.phrase, phrase, n);
    if (xQueueSend(s_q, &j, 0) != pdTRUE) {
        free(j.phrase);
        return false;
    }
    return true;
}

// Formatting a blank 7.8 MB partition erases ~2000 4 KB blocks back to back.
// Each erase stops both CPUs' flash cache for tens of ms, and SPIFFS_format
// never yields, so IDLE0, IDLE1 and the safety task starved, the task
// watchdog reset the node, and the next boot started the format again: a
// new board never came up. The linker routes SPIFFS's erase calls through
// here (-Wl,--wrap=spiffs_api_erase in CMakeLists.txt): while formatting,
// rest 20 ms after each block so both cores run. Normal writes are
// unaffected. The format takes ~2 minutes, once.
int32_t __real_spiffs_api_erase(void *fs, uint32_t addr, uint32_t size);
int32_t __wrap_spiffs_api_erase(void *fs, uint32_t addr, uint32_t size)
{
    int32_t r = __real_spiffs_api_erase(fs, addr, size);
    if (s_formatting)
        vTaskDelay(pdMS_TO_TICKS(20));
    return r;
}

static void voice_task(void *arg)
{
    esp_vfs_spiffs_conf_t c = {
        .base_path = BASE,
        .partition_label = "storage",
        .max_files = 4,
        .format_if_mount_failed = false,
    };
    esp_err_t e = esp_vfs_spiffs_register(&c);
    if (e != ESP_OK) {
        // a new board: the partition is blank. Formatting 7.8 MB takes a while.
        ESP_LOGW(TAG, "storage not formatted (%s): formatting", esp_err_to_name(e));
        s_formatting = true;
        c.format_if_mount_failed = true;
        e = esp_vfs_spiffs_register(&c);
        s_formatting = false;
    }
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "storage partition: %s", esp_err_to_name(e));
        vTaskDelete(NULL);
        return;
    }
    radio_profiles_storage_ready();  // the override file is on this partition
    char err[96];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_mounted = true;
    if (pack_open(PACK_PATH, err, sizeof(err)))
        ESP_LOGI(TAG, "word pack: %d words, %u KB", s_count, (unsigned)(s_pack_bytes / 1024));
    else
        ESP_LOGI(TAG, "%s: announcements are in CW", err);
    names_scan();
    id_load();
    xSemaphoreGive(s_lock);

    job_t j;
    for (;;) {
        if (xQueueReceive(s_q, &j, portMAX_DELAY) != pdTRUE)
            continue;
        render(&j);
        free(j.phrase);
    }
}

void voice_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_q = xQueueCreate(8, sizeof(job_t));
    // file system calls need the stack in internal RAM (flash cache is off during writes)
    xTaskCreatePinnedToCore(voice_task, "voice", 4096, NULL, 4, NULL, 0);
}

// ---- web ----

cJSON *voice_info_json(void)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "mounted", s_mounted);
    cJSON_AddBoolToObject(j, "formatting", s_formatting);
    if (!s_mounted)
        return j;
    size_t total = 0, used = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_spiffs_info("storage", &total, &used);
    cJSON_AddNumberToObject(j, "total", total);
    cJSON_AddNumberToObject(j, "used", used);
    if (s_count) {
        cJSON *p = cJSON_AddObjectToObject(j, "pack");
        cJSON_AddNumberToObject(p, "words", s_count);
        cJSON_AddNumberToObject(p, "bytes", s_pack_bytes);
        cJSON_AddNumberToObject(p, "seconds", s_pack_audio / 8000);
        const entry_t *c = pack_find("_credits");
        if (c && c->len < 4096) {
            char *t = ps_malloc(c->len + 1);
            if (t) {
                bool got = false;
                if (s_pack_ram) {
                    memcpy(t, s_pack_ram + c->off, c->len);
                    got = true;
                } else if (s_pack) {
                    got = fseek(s_pack, c->off, SEEK_SET) == 0 && fread(t, 1, c->len, s_pack) == c->len;
                }
                if (got) {
                    t[c->len] = 0;
                    cJSON_AddStringToObject(p, "credits", t);
                }
                free(t);
            }
        }
    }
    cJSON *n = cJSON_AddArrayToObject(j, "names");
    for (int i = 0; i < s_nnames; i++)
        cJSON_AddItemToArray(n, cJSON_CreateString(s_names[i]));
    xSemaphoreGive(s_lock);
    taskENTER_CRITICAL(&s_id_mux);
    float id_s = s_id_len / 8000.0f;
    taskEXIT_CRITICAL(&s_id_mux);
    if (id_s > 0)
        cJSON_AddNumberToObject(j, "id_seconds", roundf(id_s * 10) / 10);
    // custom messages 1-8: which ones exist, with their length in seconds
    cJSON *m = cJSON_AddArrayToObject(j, "msgs");
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 1; i <= MSG_COUNT; i++) {
        char path[24];
        struct stat st;
        snprintf(path, sizeof(path), MSG_PATH, i);
        float s = stat(path, &st) == 0 ? st.st_size / 8000.0f : 0;
        cJSON_AddItemToArray(m, cJSON_CreateNumber(roundf(s * 10) / 10));
    }
    xSemaphoreGive(s_lock);
    return j;
}

struct voice_up {
    FILE *f;
    char path[40];
    int kind, size, got;
};  // kind 0 pack, 1 id, 2 node name, 3 custom message
enum { UP_PACK, UP_ID, UP_NAME, UP_MSG };

// "node/2345" -> "2345", or NULL if it isn't a node number
static const char *name_node(const char *what)
{
    if (strncmp(what, "node/", 5) != 0)
        return NULL;
    const char *n = what + 5;
    size_t len = strlen(n);
    if (len < 1 || len > 7 || strspn(n, "0123456789") != len)
        return NULL;
    return n;
}

// "msg/3" -> 3, or 0 if it isn't a custom message
static int name_msg(const char *what)
{
    if (strncmp(what, "msg/", 4) != 0 || what[4] < '1' || what[4] >= '1' + MSG_COUNT || what[5])
        return 0;
    return what[4] - '0';
}

static bool what_path(const char *what, int *kind, char *path, int cap, char *err, int ecap)
{
    const char *n;
    if (strcmp(what, "pack") == 0) {
        *kind = UP_PACK;
        snprintf(path, cap, "%s", PACK_PATH);
    } else if (strcmp(what, "id") == 0) {
        *kind = UP_ID;
        snprintf(path, cap, "%s", ID_PATH);
    } else if ((n = name_node(what))) {
        *kind = UP_NAME;
        snprintf(path, cap, BASE "/" NAME_DIR "%s.ul", n);
    } else if (name_msg(what)) {
        *kind = UP_MSG;
        snprintf(path, cap, MSG_PATH, name_msg(what));
    } else {
        snprintf(err, ecap, "unknown recording \"%s\"", what);
        return false;
    }
    return true;
}

voice_up_t *voice_up_begin(const char *what, int size, char *err, int cap)
{
    if (!s_mounted) {
        snprintf(
            err, cap, s_formatting ? "storage is being formatted, try again in a minute" : "storage is not available");
        return NULL;
    }
    int kind;
    char path[40];
    if (!what_path(what, &kind, path, sizeof(path), err, cap))
        return NULL;
    int max = kind == UP_PACK ? PACK_MAX : (kind == UP_ID || kind == UP_MSG) ? CLIP_MAX : NAME_CLIP_MAX;
    if (size <= 0 || size > max) {
        snprintf(err, cap, "too big: at most %d KB (%d s)", max / 1024, max / 8000);
        return NULL;
    }
    if (kind == UP_NAME && !has_name(name_node(what)) && s_nnames >= VOICE_MAX_NAMES) {
        snprintf(err, cap, "already %d node names: delete one first", VOICE_MAX_NAMES);
        return NULL;
    }
    size_t total = 0, used = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_spiffs_info("storage", &total, &used);
    xSemaphoreGive(s_lock);
    if ((size_t)size + 64 * 1024 > total - used) {
        snprintf(err, cap, "not enough room in storage");
        return NULL;
    }
    voice_up_t *u = calloc(1, sizeof(*u));
    if (!u) {
        snprintf(err, cap, "out of memory");
        return NULL;
    }
    u->kind = kind;
    u->size = size;
    // everything goes to a new file first, so a failed upload keeps the old one
    snprintf(u->path, sizeof(u->path), "%s", path);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    u->f = fopen(PACK_NEW, "wb");
    xSemaphoreGive(s_lock);
    if (!u->f) {
        free(u);
        snprintf(err, cap, "can't write to storage");
        return NULL;
    }
    return u;
}

bool voice_up_write(voice_up_t *u, const uint8_t *d, int n, char *err, int cap)
{
    if (u->got + n > u->size) {
        snprintf(err, cap, "more data than announced");
        return false;
    }
    if (u->kind == UP_PACK && u->got < 4 && n >= 4 - u->got && memcmp(d, "ASLW" + u->got, 4 - u->got) != 0) {
        snprintf(err, cap, "not a word pack (build it with tools/voice/build_word_pack.py)");
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t w = fwrite(d, 1, n, u->f);
    xSemaphoreGive(s_lock);
    if ((int)w != n) {
        snprintf(err, cap, "storage is full");
        return false;
    }
    u->got += n;
    return true;
}

void voice_up_abort(voice_up_t *u)
{
    if (!u)
        return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (u->f)
        fclose(u->f);
    remove(PACK_NEW);
    xSemaphoreGive(s_lock);
    free(u);
}

bool voice_up_finish(voice_up_t *u, char *err, int cap)
{
    if (u->got != u->size) {
        snprintf(err, cap, "upload cut short");
        voice_up_abort(u);
        return false;
    }
    bool ok = true;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    fclose(u->f);
    u->f = NULL;
    if (u->kind == UP_PACK) {
        // check the new pack before it replaces the old one
        ok = pack_open(PACK_NEW, err, cap);
        pack_close();
        if (ok) {
            remove(PACK_PATH);
            ok = rename(PACK_NEW, PACK_PATH) == 0;
            if (!ok)
                snprintf(err, cap, "can't save the word pack");
        }
        char e2[64];
        if (!pack_open(PACK_PATH, e2, sizeof(e2)))
            ESP_LOGW(TAG, "%s", e2);
        else
            ESP_LOGI(TAG, "new word pack: %d words", s_count);
    } else {
        remove(u->path);
        ok = rename(PACK_NEW, u->path) == 0;
        if (!ok)
            snprintf(err, cap, "can't save the recording");
        if (u->kind == UP_NAME)
            names_scan();
    }
    remove(PACK_NEW);
    xSemaphoreGive(s_lock);
    if (ok && u->kind == UP_ID)
        id_load();
    free(u);
    return ok;
}

bool voice_delete(const char *what, char *err, int cap)
{
    int kind;
    char path[40];
    if (!s_mounted) {
        snprintf(err, cap, "storage is not available");
        return false;
    }
    if (!what_path(what, &kind, path, sizeof(path), err, cap))
        return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (kind == UP_PACK)
        pack_close();
    bool ok = remove(path) == 0;
    if (kind == UP_NAME)
        names_scan();
    xSemaphoreGive(s_lock);
    if (kind == UP_ID)
        id_set(NULL, 0);
    if (!ok)
        snprintf(err, cap, "nothing to delete");
    return ok;
}
