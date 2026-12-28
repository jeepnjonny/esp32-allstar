// SPDX-License-Identifier: GPL-3.0-or-later
// Optional Ethernet add-on: a W5500 module (WIZ850io style) on SPI2.
// There is no presence pin, so the driver probes the W5500 version
// register; a missing module just logs and leaves WiFi in charge.
// The Ethernet interface gets a higher route priority than WiFi, so when
// both are up ("Ethernet, with WiFi as backup") traffic uses Ethernet.
// Routing with both up on different networks:
//  - each network's own subnet goes out its own interface (lwIP netmask match);
//  - everything else goes to Ethernet's gateway, or WiFi's once Ethernet drops;
//  - TCP replies (web UI) leave by the interface they arrived on (IDF's
//    source-address route hook), so the web page works from either side;
//  - DNS follows the default interface (ESP_NETIF_SET_DNS_PER_DEFAULT_NETIF);
//  - the IAX2 socket is bound to every address, so IAX2 from beyond WiFi's
//    own subnet while Ethernet is up gets its replies through Ethernet.
#include "eth.h"
#include "wifi.h"
#include "config.h"
#include "node_state.h"
#include "board_pins.h"
#include <string.h>
#include <stdio.h>
#include "esp_eth.h"
#include "esp_eth_mac_spi.h"
#include "esp_eth_phy.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "lwip/inet.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "eth";
static esp_netif_t *s_netif;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == ETH_EVENT && id == ETHERNET_EVENT_CONNECTED) {
        g_state.eth_link = true;
        ESP_LOGI(TAG, "link up");
    } else if (base == ETH_EVENT && id == ETHERNET_EVENT_DISCONNECTED) {
        g_state.eth_link = false;
        ESP_LOGW(TAG, "link down");
        net_iface_ip(NET_IF_ETH, NULL);
    } else if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP) {
        ip_event_got_ip_t *e = data;
        char ip[16];
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&e->ip_info.ip));
        net_iface_ip(NET_IF_ETH, ip);
    } else if (base == IP_EVENT && id == IP_EVENT_ETH_LOST_IP) {
        net_iface_ip(NET_IF_ETH, NULL);
    }
}

bool eth_start(void)
{
    if (g_cfg.net_iface == IFACE_WIFI) {
        // Ethernet not used: hold a fitted module in reset (saves ~130 mA)
#if PIN_ETH_RST >= 0
        gpio_config_t rc = { .pin_bit_mask = 1ULL << PIN_ETH_RST, .mode = GPIO_MODE_OUTPUT };
        gpio_set_level(PIN_ETH_RST, 0);
        gpio_config(&rc);
#endif
        return false;
    }

#if PIN_ETH_RST >= 0
    {
        // our own reset pulse: GPIO43 also wiggles during the ROM boot log
        gpio_config_t rc = { .pin_bit_mask = 1ULL << PIN_ETH_RST, .mode = GPIO_MODE_OUTPUT };
        gpio_config(&rc);
        gpio_set_level(PIN_ETH_RST, 0);
        vTaskDelay(pdMS_TO_TICKS(2));
        gpio_set_level(PIN_ETH_RST, 1);
        vTaskDelay(pdMS_TO_TICKS(60));  // W5500 PLL lock after reset
    }
#endif

    if (PIN_ETH_INT >= 0)
        gpio_install_isr_service(0);  // the driver's INT handler needs it
    spi_bus_config_t bc = {
        .mosi_io_num = PIN_ETH_MOSI,
        .miso_io_num = PIN_ETH_MISO,
        .sclk_io_num = PIN_ETH_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    if (spi_bus_initialize(SPI2_HOST, &bc, SPI_DMA_CH_AUTO) != ESP_OK) {
        ESP_LOGE(TAG, "SPI init failed");
        return false;
    }
    spi_device_interface_config_t dc = {
        .mode = 0,
        .clock_speed_hz = 20 * 1000 * 1000,
        .queue_size = 20,
        .spics_io_num = PIN_ETH_CS,
    };
    eth_w5500_config_t wc = ETH_W5500_DEFAULT_CONFIG(SPI2_HOST, &dc);
    wc.int_gpio_num = PIN_ETH_INT;
    if (PIN_ETH_INT < 0)
        wc.poll_period_ms = 10;  // dev board build: no INT line
    eth_mac_config_t mc = ETH_MAC_DEFAULT_CONFIG();
    mc.rx_task_stack_size = 4096;
    eth_phy_config_t pc = ETH_PHY_DEFAULT_CONFIG();
    pc.reset_gpio_num = -1;  // reset done above
    esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&wc, &mc);
    esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&pc);
    esp_eth_handle_t h = NULL;
    esp_eth_config_t ec = ETH_DEFAULT_CONFIG(mac, phy);
    if (!mac || !phy || esp_eth_driver_install(&ec, &h) != ESP_OK) {
        // the W5500 init reads VERSIONR (0x04); anything else means no module
        ESP_LOGW(TAG, "no Ethernet module found, using WiFi");
        if (mac)
            mac->del(mac);
        if (phy)
            phy->del(phy);
        spi_bus_free(SPI2_HOST);
        // no module: park the released pins. MOSI low keeps a dev board's
        // RGB LED (GPIO48 on DevKitC v1.0) dark; MISO would otherwise float.
        gpio_set_direction(PIN_ETH_MOSI, GPIO_MODE_OUTPUT);
        gpio_set_level(PIN_ETH_MOSI, 0);
        gpio_set_pull_mode(PIN_ETH_MISO, GPIO_PULLDOWN_ONLY);
        return false;
    }
    g_state.eth_present = true;
    // softer edges on the SPI lines, for less radio noise (see Kconfig)
    gpio_set_drive_capability(PIN_ETH_SCLK, (gpio_drive_cap_t)CONFIG_ALLSTAR_ETH_SPI_DRIVE);
    gpio_set_drive_capability(PIN_ETH_MOSI, (gpio_drive_cap_t)CONFIG_ALLSTAR_ETH_SPI_DRIVE);
    gpio_set_drive_capability(PIN_ETH_CS, (gpio_drive_cap_t)CONFIG_ALLSTAR_ETH_SPI_DRIVE);

    uint8_t m[6];
    esp_read_mac(m, ESP_MAC_ETH);  // W5500 has no MAC of its own
    esp_eth_ioctl(h, ETH_CMD_S_MAC_ADDR, m);

    esp_netif_inherent_config_t ic = ESP_NETIF_INHERENT_DEFAULT_ETH();
    ic.route_prio = 150;  // above WiFi STA (100)
    esp_netif_config_t nc = { .base = &ic, .stack = ESP_NETIF_NETSTACK_DEFAULT_ETH };
    s_netif = esp_netif_new(&nc);
    esp_netif_set_hostname(s_netif, g_cfg.hostname[0] ? g_cfg.hostname : "allstar-node");
    net_apply_static(s_netif);
    esp_netif_attach(s_netif, esp_eth_new_netif_glue(h));
    esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_LOST_IP, on_event, NULL);
    if (esp_eth_start(h) != ESP_OK) {
        ESP_LOGE(TAG, "start failed");
        return false;
    }
    ESP_LOGI(TAG, "W5500 found, MAC %02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    return true;
}
