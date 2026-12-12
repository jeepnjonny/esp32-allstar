// SPDX-License-Identifier: GPL-3.0-or-later
// Firmware updates: upload from the web UI, or download the latest
// GitHub release. Both paths check the image (ESP32-S3, this project)
// before anything is written, show progress, and boot the new image in
// "pending verify" state: if it isn't healthy within 5 minutes the
// bootloader goes back to the previous image. The previous image can
// also be booted by hand from the System page.
#include "ota.h"
#include "ota_ver.h"
#include "config.h"
#include "node_state.h"
#include "links.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_https_ota.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "ota";

#define UPDATE_REPO "jeepnjonny/esp32-allstar"
#define RELEASE_API "https://api.github.com/repos/" UPDATE_REPO "/releases/latest"
#define ASSET_NAME  "esp32-allstar.bin"
#define HDR_LEN     (sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t))

// progress, read by the web UI
static volatile int s_state;  // ota_state_t
static volatile int s_done, s_total;
static char s_msg[128];
static char s_last[160];  // result of the last update, kept across reboots
static char s_latest_url[256], s_latest_ver[32];
static bool s_pending;

static void set_msg(int state, const char *fmt, const char *a)
{
    s_state = state;
    // TX stays locked out from the start of a write until the reboot; an
    // error ends the update, so the radio may key again.
    if (state == OTA_ERROR)
        g_state.ota_busy = false;
    snprintf(s_msg, sizeof(s_msg), fmt, a ? a : "");
}

// ---- result tracking across the reboot -------------------------------------------

static void nv_set(const char *k, const char *v)
{
    nvs_handle_t h;
    if (nvs_open("ota", NVS_READWRITE, &h) != ESP_OK)
        return;
    if (v)
        nvs_set_str(h, k, v);
    else
        nvs_erase_key(h, k);
    nvs_commit(h);
    nvs_close(h);
}

static bool nv_get(const char *k, char *out, size_t n)
{
    nvs_handle_t h;
    out[0] = 0;
    if (nvs_open("ota", NVS_READONLY, &h) != ESP_OK)
        return false;
    size_t len = n;
    bool ok = nvs_get_str(h, k, out, &len) == ESP_OK;
    nvs_close(h);
    return ok && out[0];
}

// remember what we're switching to, so the next boot can report the outcome
static void record_try(const char *to)
{
    nv_set("from", esp_app_get_description()->version);
    nv_set("try", to);
}

void ota_init(void)
{
    const char *run = esp_app_get_description()->version;
    char to[32], from[32];
    if (nv_get("try", to, sizeof(to))) {
        nv_get("from", from, sizeof(from));
        if (strcmp(to, run) == 0)
            snprintf(s_last, sizeof(s_last), "Updated from %s to %s.", from, to);
        else
            snprintf(s_last,
                     sizeof(s_last),
                     "Version %s didn't pass its startup check, so the node went back to %s.",
                     to,
                     run);
        nv_set("try", NULL);
        nv_set("last", s_last);
        ESP_LOGW(TAG, "%s", s_last);
    } else {
        nv_get("last", s_last, sizeof(s_last));
    }
    esp_ota_img_states_t st;
    s_pending =
        esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
}

// Called every 250 ms from the main loop. A new image has to show running
// audio and a network (or the setup portal) before it's kept: after 60 s
// if it's healthy, rolled back if it still isn't after 5 minutes.
void ota_health_tick(void)
{
    if (!s_pending)
        return;
    uint32_t up = uptime_s();
    bool healthy = g_state.audio_frames > 2500 && (g_state.net_up || g_state.ap_mode);
    if (up >= 60 && healthy) {
        esp_ota_mark_app_valid_cancel_rollback();
        s_pending = false;
        ESP_LOGI(TAG, "new firmware passed its startup check");
    } else if (up >= 300) {
        ESP_LOGE(TAG,
                 "new firmware unhealthy (audio %s, network %s), rolling back",
                 g_state.audio_frames > 2500 ? "ok" : "not running",
                 g_state.net_up ? "up" : "down");
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }
}

static void reboot_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}
static void reboot_soon(void)
{
    xTaskCreate(reboot_task, "ota_reboot", 2048, NULL, 5, NULL);
}

// ---- checks ----------------------------------------------------------------------

static bool check_desc(const esp_app_desc_t *d, char *err, size_t n)
{
    if (d->magic_word != ESP_APP_DESC_MAGIC_WORD) {
        snprintf(err, n, "this file isn't an app image (use %s, not the merged or bootloader file)", ASSET_NAME);
        return false;
    }
    const char *mine = esp_app_get_description()->project_name;
    if (strncmp(d->project_name, mine, sizeof(d->project_name)) != 0) {
        snprintf(err, n, "this is firmware for \"%.32s\", not %s", d->project_name, mine);
        return false;
    }
    return true;
}

static bool check_header(const uint8_t *b, esp_app_desc_t *out, char *err, size_t n)
{
    const esp_image_header_t *ih = (const void *)b;
    if (ih->magic != ESP_IMAGE_HEADER_MAGIC) {
        snprintf(err, n, "not an ESP32 firmware file");
        return false;
    }
    if (ih->chip_id != ESP_CHIP_ID_ESP32S3) {
        snprintf(err, n, "this firmware is for a different ESP32 chip");
        return false;
    }
    memcpy(out, b + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t), sizeof(*out));
    return check_desc(out, err, n);
}

// Drop links and wait for the transmitter: flash writes stall the audio
// task, and the hardware gate would cut PTT anyway.
bool ota_prepare(char *err, size_t n)
{
    if (s_state == OTA_DOWNLOADING || s_state == OTA_WRITING) {
        snprintf(err, n, "an update is already running");
        return false;
    }
    links_lock();
    int up = links_count_up();
    links_unlock();
    if (up)
        linkmgr_disconnect_all();
    for (int i = 0; i < 50 && g_state.ptt_out; i++)
        vTaskDelay(pdMS_TO_TICKS(100));
    if (g_state.ptt_out) {
        snprintf(err, n, "the transmitter is still on; try again when the channel is quiet");
        return false;
    }
    g_state.ota_busy = true;  // the safety task holds PTT off from here on
    return true;
}

// ---- upload from the browser -----------------------------------------------------

struct ota_up {
    esp_ota_handle_t h;
    const esp_partition_t *p;
    uint8_t hdr[HDR_LEN];
    size_t hdr_len;
    bool begun;
    esp_app_desc_t desc;
};

ota_up_t *ota_up_begin(size_t total, char *err, size_t n)
{
    if (!ota_prepare(err, n))
        return NULL;
    const esp_partition_t *p = esp_ota_get_next_update_partition(NULL);
    if (!p) {
        g_state.ota_busy = false;
        snprintf(err, n, "no update partition");
        return NULL;
    }
    if (total < HDR_LEN || total > p->size) {
        g_state.ota_busy = false;
        snprintf(err, n, "file size %u doesn't fit a firmware slot", (unsigned)total);
        return NULL;
    }
    ota_up_t *u = calloc(1, sizeof(*u));
    if (!u) {
        g_state.ota_busy = false;
        snprintf(err, n, "out of memory");
        return NULL;
    }
    u->p = p;
    s_total = total;
    s_done = 0;
    set_msg(OTA_WRITING, "Receiving firmware", NULL);
    return u;
}

bool ota_up_write(ota_up_t *u, const uint8_t *data, size_t len, char *err, size_t n)
{
    if (!u->begun) {
        // hold back the first bytes until the header can be checked
        size_t take = HDR_LEN - u->hdr_len;
        if (take > len)
            take = len;
        memcpy(u->hdr + u->hdr_len, data, take);
        u->hdr_len += take;
        data += take;
        len -= take;
        if (u->hdr_len < HDR_LEN)
            return true;
        if (!check_header(u->hdr, &u->desc, err, n))
            return false;
        if (esp_ota_begin(u->p, OTA_WITH_SEQUENTIAL_WRITES, &u->h) != ESP_OK) {
            snprintf(err, n, "couldn't start writing");
            return false;
        }
        u->begun = true;
        snprintf(s_msg, sizeof(s_msg), "Writing version %.31s", u->desc.version);
        if (esp_ota_write(u->h, u->hdr, HDR_LEN) != ESP_OK) {
            snprintf(err, n, "flash write failed");
            return false;
        }
        s_done += HDR_LEN;
    }
    if (len && esp_ota_write(u->h, data, len) != ESP_OK) {
        snprintf(err, n, "flash write failed");
        return false;
    }
    s_done += len;
    return true;
}

bool ota_up_finish(ota_up_t *u, char *err, size_t n)
{
    bool ok = false;
    if (!u->begun)
        snprintf(err, n, "file too short");
    else if (esp_ota_end(u->h) != ESP_OK)
        snprintf(err, n, "the image didn't verify (damaged or incomplete file)");
    else if (esp_ota_set_boot_partition(u->p) != ESP_OK)
        snprintf(err, n, "couldn't select the new image");
    else
        ok = true;
    u->begun = false;
    if (ok) {
        record_try(u->desc.version);
        set_msg(OTA_DONE, "Version %s installed, restarting", u->desc.version);
        ESP_LOGW(TAG, "uploaded %s to %s, rebooting", u->desc.version, u->p->label);
        reboot_soon();
    } else {
        set_msg(OTA_ERROR, "%s", err);
    }
    free(u);
    return ok;
}

void ota_up_abort(ota_up_t *u, const char *why)
{
    if (!u)
        return;
    if (u->begun)
        esp_ota_abort(u->h);
    set_msg(OTA_ERROR, "%s", why);
    free(u);
}

// ---- GitHub releases -------------------------------------------------------------

static char *http_get(const char *url, int max, int *status)
{
    esp_http_client_config_t hc = {
        .url = url,
        .timeout_ms = 10000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "esp32-allstar",
        .buffer_size = 2048,
        .buffer_size_tx = 2048,
    };
    esp_http_client_handle_t c = esp_http_client_init(&hc);
    if (!c)
        return NULL;
    esp_http_client_set_header(c, "Accept", "application/vnd.github+json");
    char *b = NULL;
    if (esp_http_client_open(c, 0) == ESP_OK && esp_http_client_fetch_headers(c) >= 0) {
        *status = esp_http_client_get_status_code(c);
        b = heap_caps_malloc(max + 1, MALLOC_CAP_SPIRAM);
        int got = 0, r;
        while (b && got < max && (r = esp_http_client_read(c, b + got, max - got)) > 0)
            got += r;
        if (b)
            b[got] = 0;
    }
    esp_http_client_cleanup(c);
    return b;
}

cJSON *ota_check_json(void)
{
    cJSON *o = cJSON_CreateObject();
    const char *cur = esp_app_get_description()->version;
    cJSON_AddStringToObject(o, "current", cur);
    if (!g_state.net_up) {
        cJSON_AddStringToObject(o, "error", "no network");
        return o;
    }
    if (g_cfg.net_mode == NET_AREDN)
        cJSON_AddStringToObject(o, "note", "AREDN mode: this needs a mesh node with internet access");
    int status = 0;
    char *b = http_get(RELEASE_API, 64 * 1024, &status);
    cJSON *j = b && status == 200 ? cJSON_Parse(b) : NULL;
    free(b);
    if (!j) {
        cJSON_AddStringToObject(o, "error", status == 404 ? "no releases published yet" : "couldn't reach GitHub");
        return o;
    }
    const char *tag = cJSON_GetStringValue(cJSON_GetObjectItem(j, "tag_name"));
    const char *url = NULL;
    int size = 0;
    cJSON *a;
    cJSON_ArrayForEach(a, cJSON_GetObjectItem(j, "assets"))
    {
        const char *nm = cJSON_GetStringValue(cJSON_GetObjectItem(a, "name"));
        if (nm && strcmp(nm, ASSET_NAME) == 0) {
            url = cJSON_GetStringValue(cJSON_GetObjectItem(a, "browser_download_url"));
            size = cJSON_GetNumberValue(cJSON_GetObjectItem(a, "size"));
        }
    }
    const char *notes = cJSON_GetStringValue(cJSON_GetObjectItem(j, "body"));
    const char *when = cJSON_GetStringValue(cJSON_GetObjectItem(j, "published_at"));
    const char *page = cJSON_GetStringValue(cJSON_GetObjectItem(j, "html_url"));
    if (tag) {
        cJSON_AddStringToObject(o, "latest", tag[0] == 'v' ? tag + 1 : tag);
        cJSON_AddBoolToObject(o, "newer", ver_cmp(tag, cur) > 0);
    }
    if (notes) {
        char cut[1201];
        strlcpy(cut, notes, sizeof(cut));
        cJSON_AddStringToObject(o, "notes", cut);
    }
    if (when)
        cJSON_AddStringToObject(o, "published", when);
    if (page)
        cJSON_AddStringToObject(o, "page", page);
    cJSON_AddNumberToObject(o, "size", size);
    if (tag && url && strlen(url) < sizeof(s_latest_url)) {
        strlcpy(s_latest_url, url, sizeof(s_latest_url));
        strlcpy(s_latest_ver, tag[0] == 'v' ? tag + 1 : tag, sizeof(s_latest_ver));
    } else if (tag) {
        cJSON_AddStringToObject(o, "error", "that release has no " ASSET_NAME " file");
        s_latest_url[0] = 0;
    }
    cJSON_Delete(j);
    return o;
}

static esp_err_t client_init(esp_http_client_handle_t c)
{
    esp_http_client_set_header(c, "Accept", "application/octet-stream");
    return ESP_OK;
}

static void download_task(void *arg)
{
    char err[128] = "";
    esp_http_client_config_t hc = {
        .url = s_latest_url,
        .timeout_ms = 15000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "esp32-allstar",
        .keep_alive_enable = true,
        // GitHub redirects to a signed URL several hundred bytes long
        .buffer_size = 4096,
        .buffer_size_tx = 4096,
        .max_redirection_count = 5,
    };
    esp_https_ota_config_t oc = { .http_config = &hc, .http_client_init_cb = client_init };
    esp_https_ota_handle_t h = NULL;
    esp_app_desc_t d;
    set_msg(OTA_DOWNLOADING, "Connecting to GitHub", NULL);
    if (esp_https_ota_begin(&oc, &h) != ESP_OK) {
        snprintf(err, sizeof(err), "download failed to start");
        goto fail;
    }
    if (esp_https_ota_get_img_desc(h, &d) != ESP_OK) {
        snprintf(err, sizeof(err), "couldn't read the image header");
        goto fail;
    }
    if (!check_desc(&d, err, sizeof(err)))
        goto fail;
    s_total = esp_https_ota_get_image_size(h);
    snprintf(s_msg, sizeof(s_msg), "Downloading version %.31s", d.version);
    esp_err_t e;
    while ((e = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS)
        s_done = esp_https_ota_get_image_len_read(h);
    if (e != ESP_OK || !esp_https_ota_is_complete_data_received(h)) {
        snprintf(err, sizeof(err), "download interrupted (%s)", esp_err_to_name(e));
        goto fail;
    }
    s_done = s_total;
    if (esp_https_ota_finish(h) != ESP_OK) {
        h = NULL;
        snprintf(err, sizeof(err), "the image didn't verify");
        goto fail_noabort;
    }
    record_try(d.version);
    set_msg(OTA_DONE, "Version %s installed, restarting", d.version);
    ESP_LOGW(TAG, "downloaded %s, rebooting", d.version);
    reboot_soon();
    vTaskDelete(NULL);
    return;
fail:
    if (h)
        esp_https_ota_abort(h);
fail_noabort:
    ESP_LOGE(TAG, "update failed: %s", err);
    set_msg(OTA_ERROR, "%s", err);
    vTaskDelete(NULL);
}

bool ota_install_latest(char *err, size_t n)
{
    if (!s_latest_url[0]) {
        snprintf(err, n, "check for updates first");
        return false;
    }
    if (!ota_prepare(err, n))
        return false;
    s_done = 0;
    s_total = 0;
    set_msg(OTA_DOWNLOADING, "Starting download", NULL);
    if (xTaskCreatePinnedToCore(download_task, "ota_dl", 8192, NULL, 4, NULL, 0) != pdPASS) {
        snprintf(err, n, "out of memory");
        s_state = OTA_IDLE;
        g_state.ota_busy = false;
        return false;
    }
    return true;
}

// ---- the other slot --------------------------------------------------------------

static const esp_partition_t *other_slot(esp_app_desc_t *d, bool *usable)
{
    const esp_partition_t *p = esp_ota_get_next_update_partition(NULL);
    *usable = false;
    if (!p || esp_ota_get_partition_description(p, d) != ESP_OK)
        return p;
    esp_ota_img_states_t st;
    bool bad =
        esp_ota_get_state_partition(p, &st) == ESP_OK && (st == ESP_OTA_IMG_INVALID || st == ESP_OTA_IMG_ABORTED);
    *usable = !bad && strncmp(d->project_name, esp_app_get_description()->project_name, sizeof(d->project_name)) == 0;
    return p;
}

bool ota_switch_other(char *err, size_t n)
{
    esp_app_desc_t d;
    bool usable;
    const esp_partition_t *p = other_slot(&d, &usable);
    if (!usable) {
        snprintf(err, n, "there's no usable previous version");
        return false;
    }
    if (!ota_prepare(err, n))
        return false;
    if (esp_ota_set_boot_partition(p) != ESP_OK) {
        g_state.ota_busy = false;
        snprintf(err, n, "couldn't select it");
        return false;
    }
    record_try(d.version);
    set_msg(OTA_DONE, "Switching to version %s, restarting", d.version);
    reboot_soon();
    return true;
}

cJSON *ota_info_json(void)
{
    cJSON *o = cJSON_CreateObject();
    const esp_app_desc_t *me = esp_app_get_description();
    const esp_partition_t *run = esp_ota_get_running_partition();
    cJSON *r = cJSON_AddObjectToObject(o, "running");
    cJSON_AddStringToObject(r, "version", me->version);
    cJSON_AddStringToObject(r, "date", me->date);
    cJSON_AddStringToObject(r, "time", me->time);
    cJSON_AddStringToObject(r, "slot", run ? run->label : "?");
    cJSON_AddBoolToObject(r, "pending", s_pending);
    esp_app_desc_t d;
    bool usable;
    const esp_partition_t *p = other_slot(&d, &usable);
    cJSON *ot = cJSON_AddObjectToObject(o, "other");
    cJSON_AddStringToObject(ot, "slot", p ? p->label : "?");
    if (usable) {
        cJSON_AddStringToObject(ot, "version", d.version);
        cJSON_AddStringToObject(ot, "date", d.date);
    }
    cJSON_AddBoolToObject(ot, "usable", usable);
    cJSON_AddStringToObject(o, "last", s_last);
    cJSON_AddStringToObject(o, "repo", UPDATE_REPO);
    static const char *states[] = { "idle", "downloading", "writing", "done", "error" };
    cJSON *pr = cJSON_AddObjectToObject(o, "progress");
    cJSON_AddStringToObject(pr, "state", states[s_state]);
    cJSON_AddNumberToObject(pr, "done", s_done);
    cJSON_AddNumberToObject(pr, "total", s_total);
    cJSON_AddStringToObject(pr, "msg", s_msg);
    return o;
}
