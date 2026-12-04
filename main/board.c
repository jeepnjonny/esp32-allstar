// SPDX-License-Identifier: GPL-3.0-or-later
#include "board.h"
#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"
#include "esp_system.h"

static const char *TAG = "board";
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static rmt_channel_handle_t s_led_ch;
static rmt_encoder_handle_t s_led_enc;
static bool s_hb;

static void out_pin(int pin, int level)
{
    gpio_config_t c = { .pin_bit_mask = 1ULL << pin, .mode = GPIO_MODE_OUTPUT };
    gpio_set_level(pin, level);       // set before enabling the driver
    gpio_config(&c);
    gpio_set_level(pin, level);
}

static void in_pin(int pin, bool pullup)
{
    gpio_config_t c = { .pin_bit_mask = 1ULL << pin, .mode = GPIO_MODE_INPUT,
                        .pull_up_en = pullup ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE };
    gpio_config(&c);
}

// WS2812 bit timings at a 10 MHz RMT resolution (0.1 us per tick)
static const rmt_bytes_encoder_config_t WS2812_BITS = {
    .bit0 = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },   // 0.3 us high, 0.9 us low
    .bit1 = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },   // 0.9 us high, 0.3 us low
    .flags.msb_first = 1,
};

// Turn off a dev board's onboard RGB LED: send it one "all off" pixel, then
// hold the pin low so noise on a floating pin can't clock in new colours.
// Ethernet (GPIO48) and I2S (GPIO38) take the pins over later if they are
// used; their traffic can still flash the LED on a dev board, which only
// removing the LED (or its jumper) can stop.
static void devkit_led_off(int pin)
{
    rmt_channel_handle_t ch = NULL;
    rmt_encoder_handle_t enc = NULL;
    rmt_tx_channel_config_t rc = {
        .gpio_num = pin, .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 1,
    };
    static const uint8_t off[3] = { 0, 0, 0 };
    rmt_transmit_config_t tc = { .loop_count = 0 };
    if (rmt_new_tx_channel(&rc, &ch) == ESP_OK && rmt_new_bytes_encoder(&WS2812_BITS, &enc) == ESP_OK &&
        rmt_enable(ch) == ESP_OK && rmt_transmit(ch, enc, off, sizeof(off), &tc) == ESP_OK) {
        rmt_tx_wait_all_done(ch, 10);
    }
    if (ch) { rmt_disable(ch); rmt_del_channel(ch); }
    if (enc) rmt_del_encoder(enc);
    out_pin(pin, 0);                  // low for >50 us latches the "off" pixel
}

static void shutdown_safe(void)
{
    // esp_restart() runs this (OTA, factory reset, reboot): unkey and mute
    // first. On a panic or hang the hardware heartbeat gate unkeys instead.
    gpio_set_level(PIN_PTT_REQ, 0);
    gpio_set_level(PIN_DAC_XSMT, 0);
}

void board_init(void)
{
    // PTT readback is an input before anything else: it sits behind 100k
    // on the PTT gate, so it must never be driven.
    in_pin(PIN_PTT_SENSE, false);
    // PTT next, and off. The pin has an external pull-down too.
    out_pin(PIN_PTT_REQ, 0);
    out_pin(PIN_PTT_HB, 0);
    out_pin(PIN_CTCSS_ENC, 0);        // drives a 2N7002 gate: low = encoder off
    out_pin(PIN_DAC_XSMT, 0);         // muted until audio runs
    out_pin(PIN_PANEL_SPK_EN, 0);
    out_pin(PIN_RX_SEL_A, 0);         // DB9 until configured; RX is muted digitally
    out_pin(PIN_RX_SEL_B, 0);
    out_pin(PIN_SA818_HL, 1);         // optional module: low power until told otherwise
    esp_register_shutdown_handler(shutdown_safe);

    devkit_led_off(PIN_DEVKIT_LED_V10);
    devkit_led_off(PIN_DEVKIT_LED_V11);

    in_pin(PIN_COS_DB9, false);
    in_pin(PIN_COS_DIN, false);
    in_pin(PIN_CTCSS_DET, false);
    in_pin(PIN_CFG_BTN, true);

    adc_oneshot_unit_init_cfg_t u = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&u, &s_adc));
    adc_oneshot_chan_cfg_t cc = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    adc_oneshot_config_channel(s_adc, ADC_CHANNEL_0, &cc);   // GPIO1
    adc_oneshot_config_channel(s_adc, ADC_CHANNEL_1, &cc);   // GPIO2
    adc_oneshot_config_channel(s_adc, ADC_CHANNEL_3, &cc);   // GPIO4
    adc_cali_curve_fitting_config_t cf = { .unit_id = ADC_UNIT_1, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    if (adc_cali_create_scheme_curve_fitting(&cf, &s_cali) != ESP_OK) s_cali = NULL;

    rmt_tx_channel_config_t rc = {
        .gpio_num = PIN_STATUS_LED, .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 2,
    };
    if (rmt_new_tx_channel(&rc, &s_led_ch) == ESP_OK) {
        rmt_new_bytes_encoder(&WS2812_BITS, &s_led_enc);
        rmt_enable(s_led_ch);
    }
    ESP_LOGI(TAG, "board init done");
}

void board_set_rx_sel(int sel)
{
    gpio_set_level(PIN_RX_SEL_A, sel & 1);
    gpio_set_level(PIN_RX_SEL_B, (sel >> 1) & 1);
}

void board_set_panel_spk(bool on) { gpio_set_level(PIN_PANEL_SPK_EN, on); }
void board_set_dac_mute(bool m)   { gpio_set_level(PIN_DAC_XSMT, !m); }
void board_set_ctcss_enc(bool on) { gpio_set_level(PIN_CTCSS_ENC, on); }
void board_set_ptt(bool on)       { gpio_set_level(PIN_PTT_REQ, on); }
void board_toggle_hb(void)        { s_hb = !s_hb; gpio_set_level(PIN_PTT_HB, s_hb); }
bool board_ptt_sense(void)        { return gpio_get_level(PIN_PTT_SENSE); }
// NPN buffers invert: pin low means the radio's line is high
bool board_cos_db9(void)          { return !gpio_get_level(PIN_COS_DB9); }
bool board_cos_din(void)          { return !gpio_get_level(PIN_COS_DIN); }
bool board_ctcss_det(void)        { return !gpio_get_level(PIN_CTCSS_DET); }
bool board_button(void)           { return !gpio_get_level(PIN_CFG_BTN); }

int board_adc_mv(int pin)
{
    adc_channel_t ch = pin == 1 ? ADC_CHANNEL_0 : pin == 2 ? ADC_CHANNEL_1 : ADC_CHANNEL_3;
    int raw = 0, mv = 0;
    if (adc_oneshot_read(s_adc, ch, &raw) != ESP_OK) return -1;
    if (s_cali && adc_cali_raw_to_voltage(s_cali, raw, &mv) == ESP_OK) return mv;
    return raw * 3100 / 4095;
}

void board_led(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_led_ch) return;
    static uint8_t grb[3];
    static bool sent;
    if (sent && grb[0] == g && grb[1] == r && grb[2] == b) return;   // unchanged: nothing to send
    rmt_tx_wait_all_done(s_led_ch, 5);    // the RMT reads grb while it sends
    grb[0] = g; grb[1] = r; grb[2] = b;   // WS2812 wants green, red, blue
    sent = true;
    rmt_transmit_config_t tc = { .loop_count = 0 };
    rmt_transmit(s_led_ch, s_led_enc, grb, sizeof(grb), &tc);
}
