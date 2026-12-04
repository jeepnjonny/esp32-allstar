// SPDX-License-Identifier: GPL-3.0-or-later
// SA818 / DRA818 driver. A small task sends the AT setup at boot and again
// whenever the module settings change. Each command waits for its reply
// (the module drops commands sent while it is still answering), with up to
// three tries. Setup never runs while transmitting.
#include "sa818.h"
#include "board_pins.h"
#include "config.h"
#include "node_state.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "sa818";
#define UARTN UART_NUM_1

// Below this the DC input is absent and the node runs from USB (VIN_SENSE
// is on the DC input, before the USB path). A 1 W transmit step would pull
// ~0.75 A from a USB port, so the module is held at 0.5 W.
#define USB_ONLY_MV 5500

// The module numbers CTCSS tones 1..38 in this order (0 = none).
static const float CTCSS[38] = {
    67.0, 71.9, 74.4, 77.0, 79.7, 82.5, 85.4, 88.5, 91.5, 94.8, 97.4, 100.0, 103.5,
    107.2, 110.9, 114.8, 118.8, 123.0, 127.3, 131.8, 136.5, 141.3, 146.2, 151.4,
    156.7, 162.2, 167.9, 173.8, 179.9, 186.2, 192.8, 203.5, 210.7, 218.1, 225.7,
    233.6, 241.8, 250.3,
};

static int ctcss_code(float hz)
{
    if (hz <= 0) return 0;
    int best = 0;
    for (int i = 1; i < 38; i++)
        if (fabsf(CTCSS[i] - hz) < fabsf(CTCSS[best] - hz)) best = i;
    return best + 1;
}

// Send one command and wait for a line starting with `expect`, ending in
// ":0" (success). Returns true on success.
static bool at(const char *cmd, const char *expect)
{
    char line[64];
    for (int attempt = 0; attempt < 3; attempt++) {
        uart_flush_input(UARTN);
        uart_write_bytes(UARTN, cmd, strlen(cmd));
        uart_write_bytes(UARTN, "\r\n", 2);
        int n = 0;
        TickType_t until = xTaskGetTickCount() + pdMS_TO_TICKS(1000);
        while (xTaskGetTickCount() < until && n < (int)sizeof(line) - 1) {
            uint8_t c;
            if (uart_read_bytes(UARTN, &c, 1, pdMS_TO_TICKS(50)) != 1) continue;
            if (c == '\r') continue;
            if (c == '\n') {
                line[n] = 0;
                if (strncmp(line, expect, strlen(expect)) == 0) {
                    bool ok = line[n - 1] == '0';
                    if (!ok) ESP_LOGW(TAG, "%s -> %s", cmd, line);
                    return ok;
                }
                n = 0;          // some other line: keep waiting
                continue;
            }
            line[n++] = c;
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    ESP_LOGW(TAG, "no reply to %s", cmd);
    return false;
}

static bool configure(void)
{
    char cmd[80];
    if (!at("AT+DMOCONNECT", "+DMOCONNECT")) return false;
    // BW (0 = 12.5 kHz, 1 = 25 kHz), TX MHz, RX MHz, TX tone, squelch, RX tone
    snprintf(cmd, sizeof(cmd), "AT+DMOSETGROUP=%d,%.4f,%.4f,%04d,%d,%04d",
             g_cfg.module_bw, g_cfg.module_tx_mhz, g_cfg.module_rx_mhz,
             ctcss_code(g_cfg.module_tx_tone), g_cfg.module_squelch, ctcss_code(g_cfg.module_rx_tone));
    if (!at(cmd, "+DMOSETGROUP")) return false;
    snprintf(cmd, sizeof(cmd), "AT+DMOSETVOLUME=%d", g_cfg.module_volume);
    if (!at(cmd, "+DMOSETVOLUME")) return false;
    // Filters: pre/de-emphasis, high-pass, low-pass; 0 = in circuit, 1 = bypassed.
    // Our own DSP does the 300 Hz high-pass and (optional) emphasis, so only
    // the module's low-pass stays on by default.
    int f = g_cfg.module_filters ? 0 : 1;
    snprintf(cmd, sizeof(cmd), "AT+SETFILTER=%d,%d,0", f, f);
    return at(cmd, "+DMOSETFILTER");
}

static void sa818_task(void *arg)
{
    uint32_t done_gen = 0, retry_at = 0;
    bool done = false;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        if (!g_cfg.module_enable) { g_state.module_ok = false; done = false; continue; }
        // after a failed setup, try again every 30 s (the module may have
        // been powered late, or be busy)
        bool retry = done && !g_state.module_ok && (int32_t)(now_ms() - retry_at) >= 0;
        if (done && done_gen == config_generation() && !retry) continue;
        if (g_state.ptt_out) continue;              // never reprogram while on the air
        done_gen = config_generation();
        bool was_retry = retry;
        bool ok = configure();
        g_state.module_ok = ok;
        done = true;
        retry_at = now_ms() + 30000;
        if (ok) ESP_LOGI(TAG, "module set: RX %.4f TX %.4f MHz", g_cfg.module_rx_mhz, g_cfg.module_tx_mhz);
        else if (!was_retry) ESP_LOGE(TAG, "module setup failed (is it fitted?), retrying every 30 s");
        // a settings change while we were busy is caught on the next pass
        // because done_gen was read before configure()
    }
}

void sa818_power_tick(int supply_mv)
{
    bool usb_only = supply_mv >= 0 && supply_mv < USB_ONLY_MV;
    g_state.usb_only = usb_only;
    bool high = g_cfg.module_enable && g_cfg.module_high_power && !usb_only;
    gpio_set_level(PIN_SA818_HL, !high);    // pin high = low power
}

void sa818_start(void)
{
    uart_config_t uc = {
        .baud_rate = 9600, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT,
    };
    if (uart_driver_install(UARTN, 256, 0, 0, NULL, 0) != ESP_OK) return;
    uart_param_config(UARTN, &uc);
    uart_set_pin(UARTN, PIN_SA818_TX, PIN_SA818_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    gpio_set_pull_mode(PIN_SA818_RX, GPIO_PULLUP_ONLY);   // idle high when no module is fitted
    xTaskCreatePinnedToCore(sa818_task, "sa818", 3072, NULL, 3, NULL, 0);
}
