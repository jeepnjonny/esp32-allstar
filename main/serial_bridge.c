// SPDX-License-Identifier: GPL-3.0-or-later
// The CAT port (UART1) and its TCP pass-through for remote CAT control.
//
// The port is a rear 3.5 mm logic-level jack (tip = data to the radio and
// the Icom CI-V bus, ring = data from the radio); RS232 radios use an
// external level-shifter cable on it. TX (GPIO45) drives the tip. The
// receive side is a setting (ser_line). The tip is driven by an n-MOSFET
// (Q9) and read back through another (Q8), and the ring reaches GPIO46
// through a third (Q7): all three invert, so UART TX and RX are inverted; for CI-V, RX moves to the tip
// read-back on GPIO41, where every byte we send comes back as echo, as on
// any CI-V bus. Detection (cat.c) borrows the port with serial_detect_*().
//
// A raw TCP socket (like ser2net's "raw" mode): every byte from the client
// goes out to the radio, and every byte from the radio goes back to the
// client. One client at a time; a new connection replaces the old one, so a
// half-open connection from a laptop that went to sleep never locks it out.
// There is no login on the socket, so by default only private addresses
// (home network, AREDN 10.x) may connect. Set it to accept any address only
// behind a VPN or a firewall rule.
//
// The UART driver and its buffers exist only while the bridge or the CAT
// controller (cat.c) is on. They share the port: CAT polls and commands go
// through serial_port_xfer() while no TCP client is connected, and pause
// while one is, so CAT software on a computer always gets the radio to itself.
#include "serial_bridge.h"
#include "config.h"
#include "board_pins.h"
#include <string.h>
#include "driver/uart.h"
#include "driver/gpio.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "serial";
#define SER_UART UART_NUM_1
#define SER_BUF  1024
static const int BAUDS[] = { 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 };
static volatile uint32_t s_client_ip;
static volatile bool s_uart_up;
static SemaphoreHandle_t s_mx;  // the UART: bridge traffic, CAT exchanges, setup

uint32_t serial_bridge_client(void)
{
    return s_client_ip;
}

static bool addr_private(uint32_t a)  // host byte order
{
    return (a >> 24) == 10 || (a >> 20) == (172 << 4 | 1) || (a >> 16) == (192 << 8 | 168) ||
           (a >> 16) == (169 << 8 | 254) || (a >> 24) == 127;
}

static void set_line(int line, int bps)
{
    uart_set_baudrate(SER_UART, bps);
    uart_set_pin(SER_UART,
                 PIN_CAT_TX,
                 line == SER_LINE_TIP ? PIN_CAT_TIP : PIN_CAT_RXD_N,
                 UART_PIN_NO_CHANGE,
                 UART_PIN_NO_CHANGE);
    // Q9 (tip driver) inverts TX, and Q7 (ring) and Q8 (tip read-back)
    // invert RX, so the normal line is TX and RX both inverted at the UART.
    // SER_LINE_RING_INV is for a radio with the opposite polarity.
    uint32_t inv = line == SER_LINE_RING_INV ? 0 : UART_SIGNAL_TXD_INV | UART_SIGNAL_RXD_INV;
    uart_set_line_inverse(SER_UART, inv);
}

static int cfg_bps(void)
{
    int b = g_cfg.ser_baud;
    if (b < 0 || b >= (int)(sizeof(BAUDS) / sizeof(BAUDS[0])))
        b = 3;
    return BAUDS[b];
}

static int cfg_line(void)
{
    return g_cfg.ser_line >= SER_LINE_RING && g_cfg.ser_line <= SER_LINE_RING_INV ? g_cfg.ser_line : SER_LINE_RING;
}

static bool uart_on(void)
{
    uart_config_t c = {
        .baud_rate = cfg_bps(),
        .data_bits = UART_DATA_8_BITS,
        .parity = g_cfg.ser_format == 2 ? UART_PARITY_EVEN : UART_PARITY_DISABLE,
        .stop_bits = g_cfg.ser_format == 1 ? UART_STOP_BITS_2 : UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    if (uart_driver_install(SER_UART, SER_BUF, SER_BUF, 0, NULL, 0) != ESP_OK)
        return false;
    uart_param_config(SER_UART, &c);
    set_line(cfg_line(), c.baud_rate);
    ESP_LOGI(TAG, "UART1 %d baud, format %d, line %d", c.baud_rate, g_cfg.ser_format, cfg_line());
    return true;
}

static void uart_off(void)
{
    if (uart_is_driver_installed(SER_UART))
        uart_driver_delete(SER_UART);
    // TX back to a plain low output, where the strap pull-down holds it at
    // reset (Q9 off, tip released); the receive pins are inputs only
    gpio_reset_pin(PIN_CAT_TX);
    gpio_set_direction(PIN_CAT_TX, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_CAT_TX, 0);
    gpio_reset_pin(PIN_CAT_RXD_N);
    gpio_set_direction(PIN_CAT_RXD_N, GPIO_MODE_INPUT);
    gpio_reset_pin(PIN_CAT_TIP);
    gpio_set_direction(PIN_CAT_TIP, GPIO_MODE_INPUT);
}

static int listen_on(int port)
{
    int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s < 0)
        return -1;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(s, 1) < 0) {
        ESP_LOGE(TAG, "cannot listen on TCP %d", port);
        close(s);
        return -1;
    }
    ESP_LOGI(TAG, "listening on TCP %d", port);
    return s;
}

static void drop_client(int *c)
{
    if (*c >= 0)
        close(*c);
    *c = -1;
    s_client_ip = 0;
}

static void bridge_task(void *arg)
{
    int ls = -1, cs = -1, port = 0;
    bool uart = false;
    uint32_t sig = 0;
    uint8_t buf[256];
    for (;;) {
        bool want = g_cfg.ser_enable;
        bool want_uart = want || g_cfg.cat_profile[0] != 0;
        // serial settings changed (other settings don't drop the client)
        uint32_t now_sig = (uint32_t)g_cfg.ser_tcp_port << 12 ^ g_cfg.ser_baud << 8 ^ g_cfg.ser_line << 6 ^
                           g_cfg.ser_format << 4 ^ g_cfg.ser_allow << 2 ^ 1;
        if (now_sig != sig) {
            sig = now_sig;
            drop_client(&cs);
            if (ls >= 0) {
                close(ls);
                ls = -1;
            }
            xSemaphoreTake(s_mx, portMAX_DELAY);
            s_uart_up = false;
            if (uart) {
                uart_off();
                uart = false;
            }
            xSemaphoreGive(s_mx);
            port = g_cfg.ser_tcp_port;
        }
        if (!want) {
            drop_client(&cs);
            if (ls >= 0) {
                close(ls);
                ls = -1;
            }
        }
        if (!want_uart) {
            if (uart) {
                xSemaphoreTake(s_mx, portMAX_DELAY);
                s_uart_up = false;
                uart_off();
                uart = false;
                xSemaphoreGive(s_mx);
            }
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        if (!uart) {
            xSemaphoreTake(s_mx, portMAX_DELAY);
            uart = s_uart_up = uart_on();
            xSemaphoreGive(s_mx);
        }
        if (!uart) {
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }
        if (!want) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }  // CAT only
        if (ls < 0)
            ls = listen_on(port);
        if (ls < 0) {
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }

        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(ls, &rd);
        if (cs >= 0)
            FD_SET(cs, &rd);
        struct timeval tv = { .tv_sec = 0, .tv_usec = 10000 };
        int n = select((cs > ls ? cs : ls) + 1, &rd, NULL, NULL, &tv);
        if (n > 0 && FD_ISSET(ls, &rd)) {
            struct sockaddr_in a;
            socklen_t al = sizeof(a);
            int ns = accept(ls, (struct sockaddr *)&a, &al);
            if (ns >= 0) {
                char ips[16];
                inet_ntoa_r(a.sin_addr, ips, sizeof(ips));
                uint32_t ip = ntohl(a.sin_addr.s_addr);
                if (g_cfg.ser_allow == 0 && !addr_private(ip)) {
                    ESP_LOGW(TAG, "refused %s (local network only)", ips);
                    close(ns);
                } else {
                    if (cs >= 0)
                        ESP_LOGI(TAG, "new client replaces the old one");
                    drop_client(&cs);
                    cs = ns;
                    s_client_ip = a.sin_addr.s_addr;
                    int one = 1;
                    setsockopt(cs, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
                    setsockopt(cs, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
                    struct timeval st = { .tv_sec = 2 };
                    setsockopt(cs, SOL_SOCKET, SO_SNDTIMEO, &st, sizeof(st));
                    xSemaphoreTake(s_mx, portMAX_DELAY);  // waits out a CAT exchange
                    uart_flush_input(SER_UART);
                    xSemaphoreGive(s_mx);
                    ESP_LOGI(TAG, "client %s", ips);
                }
            }
        }
        if (n > 0 && cs >= 0 && FD_ISSET(cs, &rd)) {
            int r = recv(cs, buf, sizeof(buf), 0);
            if (r <= 0) {
                ESP_LOGI(TAG, "client left");
                drop_client(&cs);
            } else
                uart_write_bytes(SER_UART, buf, r);
        }
        // Only a client reads the port: with none, the CAT controller owns it
        if (cs >= 0) {
            int r = uart_read_bytes(SER_UART, buf, sizeof(buf), 0);
            if (r > 0 && send(cs, buf, r, 0) < 0) {
                ESP_LOGI(TAG, "send failed, client dropped");
                drop_client(&cs);
            }
        }
    }
}

bool serial_port_busy(void)
{
    return s_client_ip != 0;
}

int serial_port_xfer(const uint8_t *tx,
                     int txn,
                     uint8_t *rx,
                     int rxcap,
                     int timeout_ms,
                     bool (*done)(const uint8_t *buf, int n, void *ctx),
                     void *ctx)
{
    if (!s_mx || !s_uart_up || s_client_ip)
        return -1;
    if (xSemaphoreTake(s_mx, pdMS_TO_TICKS(500)) != pdTRUE)
        return -1;
    if (!s_uart_up || s_client_ip) {
        xSemaphoreGive(s_mx);
        return -1;
    }
    uart_flush_input(SER_UART);  // stale replies and unasked reports
    if (txn > 0)
        uart_write_bytes(SER_UART, tx, txn);
    int n = 0;
    if (rx && rxcap > 0) {
        TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);
        while (n < rxcap) {
            TickType_t now = xTaskGetTickCount();
            if ((int32_t)(end - now) <= 0)
                break;
            int r = uart_read_bytes(SER_UART, rx + n, rxcap - n, pdMS_TO_TICKS(10));
            if (r > 0) {
                n += r;
                if (done && done(rx, n, ctx))
                    break;
            }
        }
    } else {
        uart_wait_tx_done(SER_UART, pdMS_TO_TICKS(timeout_ms));
    }
    xSemaphoreGive(s_mx);
    return n;
}

/* ---------- detection: cat.c borrows the port ---------- */

static bool s_detect_owned;  // the UART was off: detection opened it

const char *serial_detect_begin(void)
{
    static const char CLIENT[] = "A TCP client is using the serial port. Disconnect it and try again.";
    if (!s_mx)
        return "The CAT port is not running. Restart the node and try again.";
    if (s_client_ip)
        return CLIENT;
    if (xSemaphoreTake(s_mx, pdMS_TO_TICKS(2000)) != pdTRUE)
        return "The CAT port is busy. Try again in a few seconds.";
    if (s_client_ip) {
        xSemaphoreGive(s_mx);
        return CLIENT;
    }
    s_detect_owned = !s_uart_up;
    if (s_detect_owned && !uart_on()) {
        xSemaphoreGive(s_mx);
        return "Could not start the CAT port (out of memory). Restart the node and try again.";
    }
    return NULL;
}

void serial_detect_line(int line, int bps)
{
    uart_wait_tx_done(SER_UART, pdMS_TO_TICKS(100));
    set_line(line, bps);
    vTaskDelay(pdMS_TO_TICKS(5));
    uart_flush_input(SER_UART);
}

void serial_detect_levels(int *tip_high, int *rxd_n_high)
{
    int t = 0, r = 0;
    for (int i = 0; i < 100; i++) {
        t += !gpio_get_level(PIN_CAT_TIP);  // Q8 inverts: count the tip itself high
        r += gpio_get_level(PIN_CAT_RXD_N);
        vTaskDelay(1);
    }
    *tip_high = t;  // out of 100 samples
    *rxd_n_high = r;
}

int serial_detect_xfer(const uint8_t *tx,
                       int txn,
                       uint8_t *rx,
                       int rxcap,
                       int timeout_ms,
                       bool (*done)(const uint8_t *buf, int n, void *ctx),
                       void *ctx)
{
    uart_flush_input(SER_UART);
    if (txn > 0)
        uart_write_bytes(SER_UART, tx, txn);
    int n = 0;
    TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);
    while (rx && n < rxcap && (int32_t)(end - xTaskGetTickCount()) > 0) {
        int r = uart_read_bytes(SER_UART, rx + n, rxcap - n, pdMS_TO_TICKS(10));
        if (r > 0) {
            n += r;
            if (done && done(rx, n, ctx))
                break;
        }
    }
    if (!rx)
        uart_wait_tx_done(SER_UART, pdMS_TO_TICKS(timeout_ms));
    return n;
}

void serial_detect_end(void)
{
    uart_wait_tx_done(SER_UART, pdMS_TO_TICKS(200));
    if (s_detect_owned)
        uart_off();
    else
        set_line(cfg_line(), cfg_bps());
    s_detect_owned = false;
    xSemaphoreGive(s_mx);
}

void serial_bridge_start(void)
{
    s_mx = xSemaphoreCreateMutex();
    xTaskCreate(bridge_task, "serial", 4096, NULL, 3, NULL);
}
